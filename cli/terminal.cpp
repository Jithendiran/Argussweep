#include "cli/terminal.h"

#include <QStringDecoder>
#include <array>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace argussweep::cli {
namespace {

// Signals only say which one came; the work is done in the event loop.
int signalPipe[2] = {-1, -1};
constexpr std::array kSignals{SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGWINCH, SIGTSTP, SIGCONT};

// Runs inside a signal: writes its number, and nothing else.
void noteSignal(int number)
{
    const int saved = errno;
    const auto byte = static_cast<char>(number);
    [[maybe_unused]] const auto written = ::write(signalPipe[1], &byte, 1);
    errno = saved;
}

// Sends a signal here, or gives it back its usual effect.
void handle(int number, void (*handler)(int))
{
    struct sigaction action{};
    action.sa_handler = handler;
    action.sa_flags = SA_RESTART;
    ::sigaction(number, &action, nullptr);
}

// Writes everything, also when the terminal takes it in parts.
void put(const QByteArray &bytes)
{
    qsizetype done = 0;
    while (done < bytes.size()) {
        const auto written = ::write(STDOUT_FILENO, bytes.constData() + done, static_cast<std::size_t>(bytes.size() - done));
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            return;
        done += written;
    }
}

}  // namespace

QList<KeyPress> readKeys(const QString &input)
{
    static const std::array<std::pair<QStringView, Key>, 17> codes{{
        {u"[A", Key::Up}, {u"[B", Key::Down}, {u"[C", Key::Right}, {u"[D", Key::Left}, {u"OA", Key::Up}, {u"OB", Key::Down},
        {u"OC", Key::Right}, {u"OD", Key::Left}, {u"[5~", Key::PageUp}, {u"[6~", Key::PageDown}, {u"[H", Key::Home}, {u"[F", Key::End},
        {u"OH", Key::Home}, {u"OF", Key::End}, {u"[1~", Key::Home}, {u"[4~", Key::End}, {u"[Z", Key::BackTab},
    }};
    QList<KeyPress> out;
    for (qsizetype i = 0; i < input.size(); ++i) {
        const QChar c = input[i];
        if (c == u'\x1b') {
            const QStringView rest = QStringView(input).mid(i + 1);
            const auto code = std::ranges::find_if(codes, [&](const auto &entry) { return rest.startsWith(entry.first); });
            if (code != codes.end()) {
                out.append({code->second});
                i += code->first.size();
            } else if (rest.startsWith(u'[') || rest.startsWith(u'O')) {
                // A code of a key that does nothing here: skipped up to its last letter.
                qsizetype end = i + 2;
                while (end < input.size() && (input[end] < u'@' || input[end] > u'~'))
                    ++end;
                i = end;
            } else {
                out.append({Key::Escape});
            }
        } else if (c == u'\r' || c == u'\n') {
            out.append({Key::Enter});
        } else if (c == u'\t') {
            out.append({Key::Tab});
        } else if (c == u'\x7f' || c == u'\b') {
            out.append({Key::Backspace});
        } else if (c.isPrint()) {
            out.append({Key::Text, c});
        }
    }
    return out;
}

Terminal::Terminal(QObject *parent) : QObject(parent) {}

Terminal::~Terminal()
{
    if (!m_input)
        return;
    giveBack();
    for (const int number : kSignals)
        handle(number, SIG_DFL);
    ::close(signalPipe[0]);
    ::close(signalPipe[1]);
}

bool Terminal::open()
{
    if (::isatty(STDIN_FILENO) == 0 || ::tcgetattr(STDIN_FILENO, &m_before) != 0 || ::pipe2(signalPipe, O_CLOEXEC | O_NONBLOCK) != 0)
        return false;
    m_signals = std::make_unique<QSocketNotifier>(signalPipe[0], QSocketNotifier::Read);
    connect(m_signals.get(), &QSocketNotifier::activated, this, &Terminal::readSignal);
    m_input = std::make_unique<QSocketNotifier>(STDIN_FILENO, QSocketNotifier::Read);
    connect(m_input.get(), &QSocketNotifier::activated, this, &Terminal::readInput);
    for (const int number : kSignals)
        handle(number, noteSignal);
    take();
    return true;
}

void Terminal::take()
{
    termios raw = m_before;
    raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);  // ISIG stays: Ctrl+C and Ctrl+Z work
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    ::tcsetattr(STDIN_FILENO, TCSADRAIN, &raw);
    put("\x1b[?1049h\x1b[?25l\x1b[?7l");  // its own screen, no cursor, no wrapping of lines
    m_taken = true;
}

void Terminal::giveBack()
{
    if (!m_taken)
        return;
    put("\x1b[?7h\x1b[?25h\x1b[?1049l");
    ::tcsetattr(STDIN_FILENO, TCSADRAIN, &m_before);
    m_taken = false;
}

std::pair<int, int> Terminal::size() const
{
    winsize size{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) != 0 || size.ws_col == 0 || size.ws_row == 0)
        return {80, 24};
    return {size.ws_col, size.ws_row};
}

void Terminal::draw(const Lines &lines)
{
    if (!m_taken)
        return;
    QString screen;
    for (qsizetype i = 0; i < lines.size(); ++i)
        screen += u"\x1b[%1;1H"_s.arg(i + 1) + lines[i].ansi();
    put(screen.toUtf8());
}

void Terminal::readInput()
{
    std::array<char, 256> buffer{};
    const auto got = ::read(STDIN_FILENO, buffer.data(), buffer.size());
    if (got <= 0) {
        if (got == 0 || (errno != EINTR && errno != EAGAIN)) {
            m_input->setEnabled(false);
            Q_EMIT closed();
        }
        return;
    }
    m_unfinished.append(buffer.data(), got);
    QStringDecoder decode(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    // A character of several bytes can arrive in two parts: its start waits for the rest.
    qsizetype whole = m_unfinished.size();
    qsizetype start = whole - 1;
    while (start > 0 && whole - start < 4 && (static_cast<unsigned char>(m_unfinished[start]) & 0xc0) == 0x80)
        --start;
    const auto lead = static_cast<unsigned char>(m_unfinished[start]);
    const qsizetype length = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
    if (start + length > whole)
        whole = start;
    const QString text = decode(QByteArrayView(m_unfinished).first(whole));
    m_unfinished.remove(0, whole);
    for (const KeyPress &press : readKeys(text))
        Q_EMIT pressed(press);
}

void Terminal::readSignal()
{
    char number = 0;
    while (::read(signalPipe[0], &number, 1) == 1) {
        if (number == SIGWINCH) {
            Q_EMIT resized();
        } else if (number == SIGTSTP) {  // Ctrl+Z: the shell gets its screen back, then this program stops
            giveBack();
            handle(SIGTSTP, SIG_DFL);
            ::raise(SIGTSTP);
        } else if (number == SIGCONT) {
            handle(SIGTSTP, noteSignal);
            take();
            Q_EMIT resized();
        } else {
            Q_EMIT closed();
        }
    }
}

}  // namespace argussweep::cli
