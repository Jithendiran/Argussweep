// The terminal of the live view: its own screen, keys as they are pressed, and everything put back at the end.
#pragma once
#include "cli/live.h"

#include <QSocketNotifier>
#include <memory>
#include <termios.h>

namespace argussweep::cli {

// The keys in what was read from a terminal: letters, and the codes it sends for arrows and the like.
[[nodiscard]] QList<KeyPress> readKeys(const QString &input);

class Terminal : public QObject {
    Q_OBJECT
public:
    explicit Terminal(QObject *parent = nullptr);
    ~Terminal() override;
    Terminal(const Terminal &) = delete;
    Terminal &operator=(const Terminal &) = delete;

    // Takes the terminal over. false: there is none to take.
    [[nodiscard]] bool open();
    // Columns and rows of it now.
    [[nodiscard]] std::pair<int, int> size() const;
    // Writes one screen over the last one.
    void draw(const Lines &lines);

Q_SIGNALS:
    void pressed(const argussweep::cli::KeyPress &press);  // a key
    void resized();  // also after it was stopped and goes on
    void closed();  // it was told to end, or the terminal is gone

private:
    // Its own screen without echo and cursor.
    void take();
    // The screen as it was before.
    void giveBack();
    // Turns what arrived into key presses.
    void readInput();
    // Acts on a signal of the system that arrived.
    void readSignal();

    termios m_before{};
    bool m_taken = false;
    std::unique_ptr<QSocketNotifier> m_input, m_signals;
    QByteArray m_unfinished;  // the start of a character whose rest has not arrived
};

}  // namespace argussweep::cli
