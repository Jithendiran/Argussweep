#include "cli/canvas.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

using namespace Qt::StringLiterals;

namespace argussweep::cli {
namespace {

// Columns of one character: -1 for one that must not be written, such as a control character, a change of direction
// or a break of the line. One that the language settings do not know takes one column.
int widthOf(char32_t c)
{
    const QChar::Category category = QChar::category(c);
    if (c < 0x20 || (c >= 0x7f && c < 0xa0) || category == QChar::Other_Format || category == QChar::Separator_Line || category == QChar::Separator_Paragraph)
        return -1;
    const int width = ::wcwidth(static_cast<wchar_t>(c));
    return width < 0 ? 1 : width;
}

// The text with every character that must not be written replaced.
QString harmless(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (const char32_t c : text.toStdU32String()) {
        if (widthOf(c) < 0)
            out += u'?';
        else
            out += QString::fromUcs4(&c, 1);
    }
    return out;
}

// The colour codes of a style.
QStringView codeOf(Style style)
{
    switch (style) {
    case Style::Dim: return u"38;5;244";
    case Style::Bold: return u"1";
    case Style::Cpu: return u"38;5;39";
    case Style::Memory: return u"38;5;141";
    case Style::Gpu: return u"38;5;43";
    case Style::Network: return u"38;5;214";
    case Style::Drive: return u"38;5;78";
    case Style::Warn: return u"38;5;203";
    case Style::Current: return u"48;5;24;1;97";
    case Style::Selected: return u"48;5;24;97";
    case Style::Plain: break;
    }
    return {};
}

}  // namespace

int columns(const QString &text)
{
    int total = 0;
    for (const char32_t c : text.toStdU32String()) {
        const int width = widthOf(c);
        total += width < 0 ? 1 : width;  // written as "?"
    }
    return total;
}

QString cut(const QString &text, int width)
{
    if (columns(text) <= width)
        return text;
    QString out;
    int used = 0;
    for (const char32_t c : text.toStdU32String()) {
        const int next = widthOf(c) < 0 ? 1 : widthOf(c);
        if (used + next > width - 1)
            break;
        used += next;
        out += QString::fromUcs4(&c, 1);
    }
    return width > 0 ? out + u'…' : QString();
}

Line &Line::add(const QString &text, Style style)
{
    if (!text.isEmpty())
        m_spans.append({harmless(text), style});
    return *this;
}

Line &Line::add(const Line &other)
{
    m_spans.append(other.m_spans);
    return *this;
}

Line &Line::left(const QString &text, int width, Style style)
{
    const QString shown = cut(harmless(text), width);
    return add(shown, style).add(QString(std::max(0, width - columns(shown)), u' '), style);
}

Line &Line::right(const QString &text, int width, Style style)
{
    const QString shown = cut(harmless(text), width);
    return add(QString(std::max(0, width - columns(shown)), u' '), style).add(shown, style);
}

int Line::width() const
{
    int total = 0;
    for (const Span &span : m_spans)
        total += columns(span.text);
    return total;
}

Line Line::fitted(int width) const
{
    Line out;
    int room = std::max(0, width);
    for (const Span &span : m_spans) {
        if (room == 0)
            break;
        const int wanted = columns(span.text);
        const QString shown = wanted <= room ? span.text : cut(span.text, room);
        out.m_spans.append({shown, span.style});
        room -= columns(shown);
    }
    if (room > 0)
        out.m_spans.append({QString(room, u' '), m_spans.isEmpty() || m_spans.last().style != Style::Selected ? Style::Plain : Style::Selected});
    return out;
}

Line Line::selected() const
{
    Line out = *this;
    for (Span &span : out.m_spans)
        span.style = Style::Selected;
    return out;
}

QString Line::plain() const
{
    QString out;
    for (const Span &span : m_spans)
        out += span.text;
    return out;
}

QString Line::ansi() const
{
    QString out;
    for (const Span &span : m_spans)
        if (span.style == Style::Plain)
            out += span.text;
        else
            out += u"\x1b[%1m%2\x1b[0m"_s.arg(codeOf(span.style).toString(), span.text);
    return out;
}

Line bar(double share, int width, Style style)
{
    const int full = std::isfinite(share) ? static_cast<int>(std::lround(std::clamp(share, 0.0, 1.0) * width)) : 0;
    return Line(QString(full, u'█'), style).add(QString(std::max(0, width - full), u'░'), Style::Dim);
}

Lines area(const std::deque<double> &values, int width, int rows, double ceiling, Style style)
{
    constexpr int kSteps = 8;
    const QString blocks = u" ▁▂▃▄▅▆▇█"_s;
    Lines out;
    const int count = std::min<int>(width, static_cast<int>(values.size()));
    for (int row = rows - 1; row >= 0; --row) {
        QString text(width - count, u' ');
        for (std::size_t i = values.size() - static_cast<std::size_t>(count); i < values.size(); ++i) {
            const double value = values[i];
            int level = 0;
            if (std::isfinite(value) && value > 0 && ceiling > 0)  // something is never drawn as nothing
                level = std::max(1, static_cast<int>(std::lround(std::min(1.0, value / ceiling) * rows * kSteps)));
            text += blocks[std::clamp(level - row * kSteps, 0, kSteps)];
        }
        out.append(Line(text, style));
    }
    return out;
}

Lines card(const QString &title, int width, const Lines &body, Style style)
{
    const int inner = std::max(0, width - 4);
    const QString name = cut(title, std::max(0, width - 6));
    Lines out{Line(u"╭─ "_s, Style::Dim).add(name, style).add(u' ' + QString(std::max(0, width - 5 - columns(name)), u'─') + u'╮', Style::Dim)};
    for (const Line &line : body)
        out.append(Line(u"│ "_s, Style::Dim).add(line.fitted(inner)).add(u" │"_s, Style::Dim));
    out.append(Line(u'╰' + QString(std::max(0, width - 2), u'─') + u'╯', Style::Dim));
    return out;
}

Lines beside(const Lines &first, int width, const Lines &second, int gap)
{
    Lines out;
    for (qsizetype i = 0; i < std::max(first.size(), second.size()); ++i) {
        Line line = i < first.size() ? first[i].fitted(width) : Line().fitted(width);
        line.add(QString(gap, u' '));
        if (i < second.size())
            line.add(second[i]);
        out.append(line);
    }
    return out;
}

}  // namespace argussweep::cli
