// Every unit and every choice the settings offer.
#include "client/format.h"

#include <QLocale>
#include <QTest>

using namespace argussweep::client;
using namespace Qt::StringLiterals;

class TestFormat : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates)); }
    void numbers()
    {
        QCOMPARE(formatNumber(u"percent", 4.25), u"4.3%"_s);
        QCOMPARE(formatNumber(u"percent", 42.4), u"42%"_s);
        QCOMPARE(formatNumber(u"percent", qQNaN()), u"Not known"_s);
        QCOMPARE(formatDuration(90'061), u"1 d 1 h"_s);
        QCOMPARE(formatDuration(-5), u"0.00 s"_s);
    }
    void dataInEveryUnit()
    {
        QCOMPARE(formatNumber(u"bytes", 0), u"0 B"_s);
        QCOMPARE(formatNumber(u"bytes", 900), u"900 B"_s);
        QCOMPARE(formatNumber(u"bytes", 1536), u"1.5 KiB"_s);
        QCOMPARE(formatNumber(u"bytes", 1024 * 1024 - 1), u"1.0 MiB"_s);
        QCOMPARE(formatNumber(u"bytes", 1014.0 * 1024 * 1024), u"1,014 MiB"_s);  // never wider than four digits
        QCOMPARE(formatNumber(u"bytes", 1023.7 * 1024 * 1024), u"1.0 GiB"_s);
        QCOMPARE(formatNumber(u"bytes", 999.96 * 1024 * 1024), u"1,000 MiB"_s);
        QCOMPARE(formatNumber(u"bytes", 999.7e6, {.memory = {DataUnit::Decimal}}), u"999.7 MB"_s);
        QCOMPARE(formatNumber(u"bytes", 1.5e9, {.memory = {DataUnit::Decimal}}), u"1.5 GB"_s);
        QCOMPARE(formatNumber(u"bytes", 1e9, {.memory = {DataUnit::Binary, Magnitude::Mega}}), u"954 MiB"_s);
        QCOMPARE(formatNumber(u"bytes", 5 * 1024 * 1024, {.memory = {DataUnit::Binary, Magnitude::Giga}}), u"<0.01 GiB"_s);
        QCOMPARE(formatNumber(u"bytes", 0, {.memory = {DataUnit::Binary, Magnitude::Giga}}), u"0 GiB"_s);
        QCOMPARE(formatNumber(u"bytes", 1.5e9, {.memory = {DataUnit::Bits}}), u"12.0 Gbit"_s);
        // Each area follows its own choice only.
        const UnitChoices storage{.storage = {DataUnit::Decimal}};
        QCOMPARE(formatNumber(u"data-bytes", 2e12, storage), u"2.0 TB"_s);
        QCOMPARE(formatNumber(u"bytes", 1024, storage), u"1.0 KiB"_s);
        QCOMPARE(formatNumber(u"bytes/s", 1024, storage), u"1.0 KiB/s"_s);
        QCOMPARE(formatNumber(u"bytes/s", 2e6, {.driveSpeed = {DataUnit::Decimal}}), u"2.0 MB/s"_s);
        QCOMPARE(formatNumber(u"net-bytes/s", 0), u"0 kbit/s"_s);
        QCOMPARE(formatNumber(u"net-bytes/s", 1e6), u"8.0 Mbit/s"_s);
        QCOMPARE(formatNumber(u"net-bytes/s", 40), u"0.3 kbit/s"_s);  // little is not nothing
        QCOMPARE(formatNumber(u"net-bytes/s", 2), u"<0.1 kbit/s"_s);
        QCOMPARE(formatNumber(u"net-bytes/s", 5000), u"40 kbit/s"_s);
        QCOMPARE(formatNumber(u"net-bytes/s", 1024, {.networkSpeed = {DataUnit::Binary}}), u"1.0 KiB/s"_s);
        QCOMPARE(formatNumber(u"net-bytes/s", 1e5, {.networkSpeed = {DataUnit::Bits, Magnitude::Giga}}), u"<0.01 Gbit/s"_s);
        QCOMPARE(formatNumber(u"bits/s", 1e9, {.networkSpeed = {DataUnit::Binary}}), u"1 Gbit/s"_s);  // a link speed
    }
    void temperatureAndFrequency()
    {
        QCOMPARE(formatNumber(u"celsius", 50), u"50 °C"_s);
        QCOMPARE(formatNumber(u"celsius", 50, {.temperature = TemperatureUnit::Fahrenheit}), u"122 °F"_s);
        QCOMPARE(formatNumber(u"celsius", 50, {.temperature = TemperatureUnit::Kelvin}), u"323 K"_s);
        QCOMPARE(formatNumber(u"hertz", 4.2e9), u"4.20 GHz"_s);
        QCOMPARE(formatNumber(u"hertz", 4.2e8), u"420 MHz"_s);
        QCOMPARE(formatNumber(u"hertz", 4.2e9, {.frequency = FrequencyUnit::Megahertz}), u"4,200 MHz"_s);
        QCOMPARE(formatNumber(u"hertz", 4.2e8, {.frequency = FrequencyUnit::Gigahertz}), u"0.42 GHz"_s);
    }
    void readingsFollowTheirArea()
    {
        const auto text = [](const QString &id, const QString &unit, const UnitChoices &choices) {
            const MetricInfo info{.id = id, .label = {}, .unit = unit, .access = {}, .section = {}, .source = {}, .help = {}};
            return formatReading({id, ReadingStatus::Ok, 2e9}, info, choices);
        };
        const UnitChoices choices{.memory = {DataUnit::Binary, Magnitude::Mega}, .storage = {DataUnit::Decimal}};
        QCOMPARE(text(u"memory.used"_s, u"bytes"_s, choices), u"1,907 MiB"_s);
        QCOMPARE(text(u"disk.size"_s, u"bytes"_s, choices), u"2.0 GB"_s);
        QCOMPARE(text(u"bluetooth.receive.rate"_s, u"bytes/s"_s, choices), text(u"net.receive.rate"_s, u"bytes/s"_s, choices));
        QCOMPARE(text(u"bluetooth.receive.total"_s, u"bytes"_s, choices), u"2.0 GB"_s);
        QCOMPARE(text(u"volume.free"_s, u"bytes"_s, choices), u"2.0 GB"_s);
        QCOMPARE(text(u"net.send.total"_s, u"bytes"_s, choices), u"2.0 GB"_s);
        QCOMPARE(text(u"process.io.read_bytes"_s, u"bytes"_s, choices), u"2.0 GB"_s);
        QCOMPARE(text(u"net.send.rate"_s, u"bytes/s"_s, choices), u"16.0 Gbit/s"_s);
    }
    void roundTopsOfGraphs()
    {
        const auto top = [](const QString &unit, double value, const UnitChoices &choices = {}) {
            return formatNumber(unit, niceCeiling(unit, value, choices), choices);
        };
        QCOMPARE(top(u"bytes/s"_s, 0), u"100.0 KiB/s"_s);
        QCOMPARE(top(u"bytes/s"_s, 130 * 1024), u"200.0 KiB/s"_s);
        QCOMPARE(top(u"bytes/s"_s, 600 * 1024), u"1.0 MiB/s"_s);
        QCOMPARE(top(u"bytes"_s, 3.1 * 1024 * 1024 * 1024), u"5.0 GiB"_s);
        QCOMPARE(top(u"net-bytes/s"_s, 0), u"100 kbit/s"_s);
        QCOMPARE(top(u"net-bytes/s"_s, 3e6), u"50.0 Mbit/s"_s);
        QCOMPARE(top(u"bytes/s"_s, 0, {.driveSpeed = {DataUnit::Binary, Magnitude::Mega}}), u"0.10 MiB/s"_s);
        QCOMPARE(top(u"bytes/s"_s, 3e6, {.driveSpeed = {DataUnit::Decimal, Magnitude::Mega}}), u"5.00 MB/s"_s);
        QCOMPARE(niceCeiling(u"watts", 13), 20.0);
        QCOMPARE(niceCeiling(u"count", 0), 1.0);
        for (const double value : {1.0, 999.0, 1023.0, 1e6, 7.7e9})
            QVERIFY(niceCeiling(u"bytes/s", value) >= value);
    }
    void unitsOnTheAxisAreThoseOfTheValue()
    {
        QCOMPARE(formatNumber(u"net-bytes/s"_s, 60e6, {}), u"480.0 Mbit/s"_s);
        QCOMPARE(formatNumber(u"bits/s"_s, 480e6, {}), u"480 Mbit/s"_s);
        QCOMPARE(formatNumber(u"bits/s"_s, 2.5e9, {}), u"2.5 Gbit/s"_s);
    }
    void missingValuesAreNeverZero()
    {
        const MetricInfo info{.id = u"gpu.usage"_s, .label = {}, .unit = u"percent"_s, .access = {}, .section = {}, .source = {}, .help = {}};
        for (const auto status : {ReadingStatus::Waiting, ReadingStatus::NeedsAdmin, ReadingStatus::Unsupported, ReadingStatus::Failed})
            QVERIFY(!formatReading({info.id, status, 0.0}, info).contains(u'0'));
        QCOMPARE(formatReading({info.id, ReadingStatus::Ok, 0.0}, info), u"0.0%"_s);
    }
};
QTEST_GUILESS_MAIN(TestFormat)
#include "test_format.moc"
