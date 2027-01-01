// Drawing in a terminal: lines of coloured text with a known width, and the few shapes the live view is made of.
#pragma once
#include <QList>
#include <QString>
#include <QStringList>
#include <deque>

namespace argussweep::cli {

enum class Style { Plain, Dim, Bold, Cpu, Memory, Gpu, Network, Drive, Warn, Current, Selected };

// One line of the screen. Every text that goes in is made harmless: names of programs and files are chosen by others,
// and a control character in one of them must never reach the terminal.
class Line {
public:
    Line() = default;
    Line(const QString &text, Style style = Style::Plain) { add(text, style); }  // NOLINT: a text is a line
    // Appends text.
    Line &add(const QString &text, Style style = Style::Plain);
    // Appends another line.
    Line &add(const Line &other);
    // Appends text cut or filled with spaces to exactly `width` columns, at the left side of them.
    Line &left(const QString &text, int width, Style style = Style::Plain);
    // The same, with the text at the right.
    Line &right(const QString &text, int width, Style style = Style::Plain);
    // Columns the line takes.
    [[nodiscard]] int width() const;
    // The line cut or filled to exactly `width` columns.
    [[nodiscard]] Line fitted(int width) const;
    // The same text, all of it marked as chosen.
    [[nodiscard]] Line selected() const;
    // The text alone.
    [[nodiscard]] QString plain() const;
    // With the colour codes.
    [[nodiscard]] QString ansi() const;

private:
    struct Span {
        QString text;
        Style style;
    };
    QList<Span> m_spans;
};
using Lines = QList<Line>;

// Columns a text takes in a terminal.
[[nodiscard]] int columns(const QString &text);
// The start of `text` that fits into `width` columns; a cut text ends with "…".
[[nodiscard]] QString cut(const QString &text, int width);
// A horizontal bar: `share` from 0 to 1.
[[nodiscard]] Line bar(double share, int width, Style style);
// A graph `rows` high of the newest `width` values; the newest is at the right. A value that is not known (NaN) is a gap.
// `ceiling`: what fills the whole height.
[[nodiscard]] Lines area(const std::deque<double> &values, int width, int rows, double ceiling, Style style);
// A box with a title around some lines, `width` columns wide.
[[nodiscard]] Lines card(const QString &title, int width, const Lines &body, Style style = Style::Bold);
// Two blocks side by side; the first is `width` columns wide.
[[nodiscard]] Lines beside(const Lines &first, int width, const Lines &second, int gap = 1);

}  // namespace argussweep::cli
