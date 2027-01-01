// Every unit and every choice the settings offer.
#include "client/format.h"
#include "client/unit_settings.h"

#include <KConfig>
#include <QLocale>
#include <QTemporaryDir>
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
    // Texts that a collector or the service already wrote with a size in them, and speeds of a connection.
    void writtenSizesAndLinkSpeeds()
    {
        const auto text = [](const QString &id, const QString &unit, const QVariant &value, const UnitChoices &choices) {
            const MetricInfo info{.id = id, .label = {}, .unit = unit, .access = {}, .section = {}, .source = {}, .help = {}};
            return formatReading({id, ReadingStatus::Ok, value}, info, choices);
        };
        const QString caches = u"6 × 32 KiB · 2 × 1 MiB"_s;
        const UnitChoices decimal{.memory = {DataUnit::Decimal}};
        QCOMPARE(text(u"cpu.cache.l1d"_s, u"text"_s, caches, {}), caches);  // as written while nothing is chosen
        QCOMPARE(text(u"cpu.cache.l1d"_s, u"text"_s, caches, decimal), u"6 × 32.8 kB · 2 × 1.0 MB"_s);
        QCOMPARE(text(u"cpu.model"_s, u"text"_s, caches, decimal), caches);
        QCOMPARE(formatLimit(u"8 MiB"_s), u"8 MiB"_s);
        QCOMPARE(formatLimit(u"8 MiB"_s, decimal), u"8.4 MB"_s);
        QCOMPARE(formatLimit(u"524288"_s), u"524,288"_s);
        QCOMPARE(formatLimit(u"2000000 µs"_s), u"2,000,000 µs"_s);
        QCOMPARE(formatLimit(u"No limit"_s), u"No limit"_s);
        QCOMPARE(formatLimit(u"Open files"_s), u"Open files"_s);
        const UnitChoices bytes{.networkSpeed = {DataUnit::Decimal}};
        QCOMPARE(text(u"net.link_speed"_s, u"bits/s"_s, 480e6, {}), u"480 Mbit/s"_s);
        QCOMPARE(text(u"net.link_speed"_s, u"bits/s"_s, 480e6, bytes), u"60.0 MB/s"_s);
        QCOMPARE(text(u"usb.speed"_s, u"bits/s"_s, 480e6, bytes), u"480 Mbit/s"_s);  // a USB speed is a name
    }
    // The choices the window saved are what the command line reads.
    void savedUnitChoices()
    {
        const QTemporaryDir folder;
        KConfig file(folder.filePath(u"settings"_s), KConfig::SimpleConfig);
        KConfigGroup general = file.group(u"General"_s);
        QCOMPARE(unitChoices(readUnitSettings(general)).temperature, TemperatureUnit::Fahrenheit);  // en_US
        general.writeEntry("Temperature", 0);
        general.writeEntry("MemoryUnit", 1);
        general.writeEntry("MemorySize", 99);  // not in its list
        const UnitChoices choices = unitChoices(readUnitSettings(general));
        QCOMPARE(choices.temperature, TemperatureUnit::Celsius);
        QCOMPARE(choices.memory.unit, DataUnit::Decimal);
        QCOMPARE(choices.memory.size, Magnitude::Automatic);
        QCOMPARE(choices.networkSpeed.unit, DataUnit::Bits);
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
