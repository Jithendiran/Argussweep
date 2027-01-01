#include "client/format.h"

#include <KLocalizedString>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>
#include <array>
#include <cmath>

using namespace Qt::StringLiterals;

namespace argussweep::client {
namespace {

constexpr double kGiga = 1e9, kMega = 1e6;
constexpr double kBitsPerByte = 8;
constexpr double kBinaryStep = 1024, kDecimalStep = 1000;
constexpr double kFourDigits = 1000;
constexpr int kLargestMagnitude = 5;  // peta
constexpr double kQuietCeiling = 100;  // graphs start at 100 K, so that a few bytes of a quiet device do not fill them
constexpr qint64 kMinute = 60, kHour = 3600, kDay = 86'400;

// A number with this many decimals, as the user's language writes it.
QString fixed(double value, int digits) { return QLocale().toString(value, 'f', digits); }

// The amount kinds and their choice.
struct DataKind {
    const DataFormat *format;
    bool perSecond;
};
// How this unit's amounts are written: the user's choice for storage, memory or network. Nothing for other units.
std::optional<DataKind> dataKind(QStringView unit, const UnitChoices &choices)
{
    if (unit == u"bytes")
        return DataKind{&choices.memory, false};
    if (unit == u"data-bytes")
        return DataKind{&choices.storage, false};
    if (unit == u"bytes/s")
        return DataKind{&choices.driveSpeed, true};
    if (unit == u"net-bytes/s")
        return DataKind{&choices.networkSpeed, true};
    return std::nullopt;
}

// How much larger the next unit is: 1024 or 1000.
double stepOf(DataUnit unit) { return unit == DataUnit::Binary ? kBinaryStep : kDecimalStep; }

// An amount in the largest unit that fits, or always in the size the user chose.
QString amount(double quantity, DataUnit unit, Magnitude size, bool perSecond)
{
    const double step = stepOf(unit);
    int magnitude = static_cast<int>(size);
    int digits = 0;
    if (size == Magnitude::Automatic) {
        // Half of the last shown digit below the next size already counts as the next size: no "1,024 KiB".
        const double next = step - (step > kFourDigits ? 0.5 : 0.05);
        while (magnitude < kLargestMagnitude && std::abs(quantity) >= next) {
            quantity /= step;
            ++magnitude;
        }
        if (unit == DataUnit::Bits && magnitude < 2) {  // network speeds are never shown in single bits
            if (magnitude == 0)
                quantity /= step;
            magnitude = 1;
            // A few packets now and then are not nothing: "0.3 kbit/s", not "0 kbit/s".
            if (quantity > 0 && quantity < 0.05)
                return i18nc("less than the smallest number shown, then its unit", "<%1 %2", fixed(0.1, 1), dataSymbol(unit, Magnitude::Kilo, perSecond));
            digits = quantity > 0 && quantity < 9.95 ? 1 : 0;
        } else {
            digits = magnitude == 0 || std::abs(quantity) >= kFourDigits - 0.05 ? 0 : 1;  // "1,014 MiB" is as wide as "888.8 MiB"
        }
    } else {
        quantity /= std::pow(step, magnitude);
        const double size_ = std::abs(quantity);
        digits = size_ == 0 || size_ >= 100 ? 0 : size_ >= 10 ? 1 : 2;
        if (size_ > 0 && size_ < 0.005) {  // there is something, so it is not shown as nothing
            return i18nc("less than the smallest number shown, then its unit", "<%1 %2", fixed(0.01, 2),
                         dataSymbol(unit, static_cast<Magnitude>(magnitude), perSecond));
        }
    }
    return i18nc("an amount and its unit", "%1 %2", fixed(quantity, digits), dataSymbol(unit, static_cast<Magnitude>(magnitude), perSecond));
}

// "480 Mbit/s", not "480.0 Mbit/s": these speeds are round.
QString wholeNumber(QString text)
{
    text.replace(QLocale().decimalPoint() + u"0 "_s, u" "_s);
    return text;
}

// Bytes, or bits when the user chose them, with "/s" for a speed.
QString data(double bytes, const DataFormat &format, bool perSecond)
{
    return amount(format.unit == DataUnit::Bits ? bytes * kBitsPerByte : bytes, format.unit, format.size, perSecond);
}

// Degrees in the user's unit.
QString temperature(double celsius, TemperatureUnit unit)
{
    switch (unit) {
    case TemperatureUnit::Fahrenheit: return i18n("%1 °F", fixed(celsius * 9 / 5 + 32, 0));
    case TemperatureUnit::Kelvin: return i18n("%1 K", fixed(celsius + 273.15, 0));
    case TemperatureUnit::Celsius: break;
    }
    return i18n("%1 °C", fixed(celsius, 0));
}

// Hertz in the user's unit; the larger one from 1 GHz when that is left to the app.
QString frequency(double hertz, FrequencyUnit unit)
{
    const bool giga = unit == FrequencyUnit::Gigahertz || (unit == FrequencyUnit::Automatic && hertz >= kGiga);
    return giga ? i18n("%1 GHz", fixed(hertz / kGiga, 2)) : i18n("%1 MHz", fixed(hertz / kMega, 0));
}

// 1, 2 or 5 times a power of ten, not below `value`.
double roundNumber(double value)
{
    if (value <= 0)
        return 1;
    const double power = std::pow(10, std::floor(std::log10(value)));
    for (const double step : {1.0, 2.0, 5.0})
        if (step * power >= value)
            return step * power;
    return 10 * power;
}

// A size that a collector or the service already wrote, such as "32 KiB", in the user's memory unit. As it stands while
// the user has chosen none: "32 KiB" is shorter than "32.0 KiB".
QString writtenSize(const QString &number, QStringView symbol, const QString &asWritten, const DataFormat &memory)
{
    if (memory.unit == DataUnit::Binary && memory.size == Magnitude::Automatic)
        return asWritten;
    static constexpr std::array<QStringView, 4> kWritten{u"B", u"KiB", u"MiB", u"GiB"};
    const auto power = std::ranges::find(kWritten, symbol) - kWritten.begin();
    return data(number.toDouble() * std::pow(kBinaryStep, static_cast<double>(power)), memory, false);
}

// Every size inside a text, as writtenSize() gives it: "6 × 32 KiB" keeps its "6 ×".
QString writtenSizes(QString text, const DataFormat &memory)
{
    static const QRegularExpression size(u"([0-9]+) ([KMG]iB)"_s);
    const auto matches = [&] {
        QList<QRegularExpressionMatch> all;
        for (auto it = size.globalMatch(text); it.hasNext();)
            all.prepend(it.next());  // replaced from the end, so that the places before stay
        return all;
    }();
    for (const QRegularExpressionMatch &match : matches)
        text.replace(match.capturedStart(), match.capturedLength(), writtenSize(match.captured(1), match.capturedView(2), match.captured(), memory));
    return text;
}

}  // namespace

// Memory, drives and networks have their own settings. The id says which of them a number of bytes belongs to.
QString shownUnit(const MetricInfo &info)
{
    if (info.unit == u"bytes/s" && (info.id.startsWith(u"net.") || info.id.startsWith(u"bluetooth.")))
        return u"net-bytes/s"_s;
    if (info.unit == u"bytes")
        for (const QStringView area : {u"disk.", u"volume.", u"net.", u"bluetooth.", u"process.io."})
            if (info.id.startsWith(area))
                return u"data-bytes"_s;
    return info.unit;
}

QString dataSymbol(DataUnit unit, Magnitude size, bool perSecond)
{
    static constexpr std::array kBinary{"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    static constexpr std::array kDecimal{"B", "kB", "MB", "GB", "TB", "PB"};
    static constexpr std::array kBits{"bit", "kbit", "Mbit", "Gbit", "Tbit", "Pbit"};
    const auto &names = unit == DataUnit::Binary ? kBinary : unit == DataUnit::Decimal ? kDecimal : kBits;
    const QString name = QString::fromLatin1(names.at(static_cast<std::size_t>(size)));
    return perSecond ? i18nc("a unit per second, for example MiB/s", "%1/s", name) : name;
}

double niceCeiling(QStringView unit, double value, const UnitChoices &choices)
{
    value = std::isfinite(value) ? std::max(0.0, value) : 0;
    const auto kind = dataKind(unit, choices);
    const bool linkSpeed = unit == u"bits/s";
    if (!kind && !linkSpeed)
        return roundNumber(value);
    const DataFormat format = linkSpeed ? DataFormat{DataUnit::Bits} : *kind->format;
    const double perByte = kind && format.unit == DataUnit::Bits ? kBitsPerByte : 1;
    const double step = stepOf(format.unit);
    const double target = std::max(value * perByte, kQuietCeiling * step);
    // Round in the size on screen: the chosen one, or the one the automatic writing would pick.
    double size = std::pow(step, static_cast<int>(format.size));
    if (format.size == Magnitude::Automatic)
        for (size = 1; target / size >= step;)
            size *= step;
    double top = roundNumber(target / size);
    if (format.size == Magnitude::Automatic && top > step / 2)
        return size * step / perByte;  // "1000 KiB" is written as 1 MiB
    return top * size / perByte;
}

QString formatDuration(double seconds)
{
    seconds = std::max(0.0, seconds);
    const auto total = qint64(seconds);
    const qint64 days = total / kDay, hours = total % kDay / kHour, minutes = total % kHour / kMinute;
    if (days > 0)
        return i18nc("duration: days, hours", "%1 d %2 h", days, hours);
    if (hours > 0)
        return i18nc("duration: hours, minutes", "%1 h %2 min", hours, minutes);
    if (minutes > 0)
        return i18nc("duration: minutes, seconds", "%1 min %2 s", minutes, total % kMinute);
    return i18nc("duration: seconds", "%1 s", fixed(seconds, seconds < 10 ? 2 : 0));
}

QString formatLimit(const QString &cell, const UnitChoices &choices)
{
    static const QRegularExpression size(u"^([0-9]+) (B|KiB|MiB|GiB)$"_s), number(u"^([0-9]+)( µs| s)?$"_s);
    if (const auto match = size.match(cell); match.hasMatch())
        return writtenSize(match.captured(1), match.capturedView(2), cell, choices.memory);
    if (const auto match = number.match(cell); match.hasMatch())
        return QLocale().toString(match.captured(1).toULongLong()) + match.captured(2);
    return cell;
}

QString formatNumber(QStringView unit, double value, const UnitChoices &choices)
{
    if (!std::isfinite(value))
        return i18n("Not known");
    if (unit == u"percent")
        return i18nc("percentage", "%1%", fixed(value, value < 10 ? 1 : 0));
    if (const auto kind = dataKind(unit, choices))
        return data(value, *kind->format, kind->perSecond);
    if (unit == u"bits/s")  // the speed of a connection: always as it is sold
        return wholeNumber(amount(value, DataUnit::Bits, Magnitude::Automatic, true));
    if (unit == u"hertz")
        return frequency(value, choices.frequency);
    if (unit == u"celsius")
        return temperature(value, choices.temperature);
    if (unit == u"watts")
        return i18n("%1 W", fixed(value, 1));
    if (unit == u"volts")
        return i18n("%1 V", fixed(value, 2));
    if (unit == u"rpm")
        return i18nc("turns per minute", "%1 RPM", fixed(value, 0));
    if (unit == u"seconds")
        return formatDuration(value);
    return QLocale().toString(qint64(value));
}

QString formatReading(const Reading &reading, const MetricInfo &info, const UnitChoices &choices)
{
    switch (reading.status) {
    case ReadingStatus::Ok: break;
    case ReadingStatus::Waiting: return i18nc("a value that needs a second reading", "Measuring…");
    case ReadingStatus::NeedsAdmin: return i18n("Needs administrator access");
    case ReadingStatus::Unsupported: return i18n("Not reported");
    case ReadingStatus::Failed: return i18n("Could not be read");
    }
    if (reading.value.typeId() == QMetaType::QString)
        return info.id.startsWith(u"cpu.cache.") ? writtenSizes(reading.value.toString(), choices.memory) : reading.value.toString();
    // The speed of a network connection is sold in bits; who chose bytes for network speed reads it in bytes too.
    if (info.unit == u"bits/s" && info.id.startsWith(u"net.") && choices.networkSpeed.unit != DataUnit::Bits)
        return data(reading.value.toDouble() / kBitsPerByte, choices.networkSpeed, true);
    return formatNumber(shownUnit(info), reading.value.toDouble(), choices);
}

}  // namespace argussweep::client
