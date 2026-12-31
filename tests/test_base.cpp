// Files, text, numbers and rates, and the identity of a process.
#include "core/base/ethernet.h"
#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/wifi.h"
#include "core/collectors/collectors.h"
#include "core/collectors/link.h"
#include "core/base/rate.h"
#include "core/collectors/privileged.h"
#include "core/process/app_id.h"
#include "core/process/control.h"
#include "core/process/handle.h"
#include "core/process/lists.h"

#include <QStringDecoder>
#include <QTemporaryFile>
#include <QTest>
#include <linux/nl80211.h>
#include <array>
#include <random>

using namespace argussweep;

class TestBase : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void numbers()
    {
        QCOMPARE(parseNumber<int>("-12"), std::optional(-12));
        QVERIFY(!parseNumber<int>(""));
        QVERIFY(!parseNumber<int>("12 "));
        QVERIFY(!parseNumber<std::uint8_t>("256"));
        QCOMPARE(parseBytes("12 kB"), std::optional<std::uint64_t>(12288));
        QVERIFY(!parseBytes("99999999999999999999 kB"));
        QVERIFY(!parseBytes("18446744073709551615 kB"));
        QCOMPARE(parseDecimal("3.25"), std::optional(3.25));
    }
    void fields()
    {
        QCOMPARE(findField("VmRSSx:\t1 kB\nVmRSS:\t2 kB\n", "VmRSS").value_or(""), std::string_view("2 kB"));
        QVERIFY(!findField("VmRSS", "VmRSS"));
        QVERIFY(!findField("", "VmRSS"));
    }
    void unsafeTextIsCleaned()
    {
        QCOMPARE(cleanText(std::string_view("a\0b\0", 4), 100), std::string("a b"));
        QCOMPARE(cleanText("a\x1b[31mred", 100), std::string("a [31mred"));
        QCOMPARE(cleanText("\xff\xc3", 100), std::string("\xEF\xBF\xBD\xEF\xBF\xBD"));
        QCOMPARE(cleanText("grün", 100), std::string("grün"));
        QCOMPARE(cleanText("\xED\xA0\x80", 100).size(), size_t(9));  // half of a surrogate pair
        QVERIFY(cleanText(std::string(9000, 'x'), 4096).size() == 4096);
        QCOMPARE(unescape("a\\x2db\\040c\\"), std::string("a-b c\\"));
    }
    void ratesIgnoreImpossibleSteps()
    {
        CounterRate rate;
        QVERIFY(!rate.update(100, 1.0));
        QCOMPARE(rate.update(300, 2.0), std::optional(200.0));
        QVERIFY(!rate.update(50, 3.0));     // counter started again
        QVERIFY(!rate.update(60, 3.0));     // no time passed
        QVERIFY(!rate.update(900, 100.0));  // after a suspend
        QCOMPARE(rate.update(901, 101.0), std::optional(1.0));
    }
    void filesAreLimited()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        file.write(QByteArray(100'000, 'x'));
        file.flush();
        QCOMPARE(readFile(file.fileName().toStdString(), 5000)->size(), size_t(5000));
        QCOMPARE(readFile("/does/not/exist").error(), ENOENT);
        QVERIFY(readFile("/proc/self/maps", kLargeFileLimit)->size() > 4096);  // files that say they are empty
    }
    void processNamesCannotBreakStat()
    {
        const auto stat = parseProcessStat("42 (evil) R 1 (x) S 7 42 42 0 -1 4194304 10 0 2 0 300 200 0 0 20 -5 9 0 777 1000 50 "
                                           "18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0 0 0 0");
        QVERIFY(stat.has_value());
        QCOMPARE(stat->name, std::string_view("evil) R 1 (x"));
        QCOMPARE(stat->state, 'S');
        QCOMPARE(stat->parent, 7);
        QCOMPARE(stat->cpuTicks, std::uint64_t(500));
        QCOMPARE(stat->nice, -5);
        QCOMPARE(stat->threads, 9U);
        QCOMPARE(stat->startTicks, std::uint64_t(777));
        QCOMPARE(stat->residentPages, std::uint64_t(50));
        QCOMPARE(stat->lastCpu, 3);
        QVERIFY(!parseProcessStat("42 (short) S 1"));
        QVERIFY(!parseProcessStat(")("));
    }
    void appIds_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("app");
        const QString user = QStringLiteral("/user.slice/user-1000.slice/user@1000.service/");
        QTest::newRow("scope") << user + QStringLiteral("app.slice/app-com.microsoft.VSCode-1974.scope") << QStringLiteral("com.microsoft.VSCode");
        QTest::newRow("service") << user + QStringLiteral("app.slice/app-org.kde.dolphin@a5ee48308ff3476d.service") << QStringLiteral("org.kde.dolphin");
        QTest::newRow("launcher") << user + QStringLiteral("app.slice/app-gnome-org.gnome.Maps-22.scope") << QStringLiteral("org.gnome.Maps");
        QTest::newRow("escaped") << user + QStringLiteral("app.slice/app-google\\x2dchrome@12ab.service") << QStringLiteral("google-chrome");
        QTest::newRow("autostart") << user + QStringLiteral("app.slice/app-geoclue\\x2ddemo@autostart.service") << QStringLiteral("geoclue-demo");
        QTest::newRow("tab inside app") << user + QStringLiteral("app.slice/app-org.kde.konsole-9.scope/tab(12).scope") << QStringLiteral("org.kde.konsole");
        QTest::newRow("system") << QStringLiteral("/system.slice/cups.service") << QStringLiteral("unit:cups.service");
        QTest::newRow("kernel") << QStringLiteral("/") << QString();
    }
    void appIds()
    {
        QFETCH(QString, path);
        QTEST(QString::fromStdString(appIdFromCgroup(path.toStdString())), "app");
    }
    void addresses()
    {
        QCOMPARE(socketAddress("0100007F:1F90"), std::string("127.0.0.1:8080"));
        QCOMPARE(socketAddress("00000000000000000000000001000000:0000"), std::string("[::1]:*"));
        QCOMPARE(socketAddress("0100007F"), std::string("?"));
        QCOMPARE(socketAddress("zz"), std::string("?"));
    }
    void cpuLists()
    {
        const auto set = parseCpuList("0-2,5");
        QVERIFY(set && CPU_COUNT(&*set) == 4 && CPU_ISSET(5, &*set));
        for (const char *bad : {"", "a", "3-1", "0-", ",", "99999", "0-4294967295"})
            QVERIFY2(!parseCpuList(bad), bad);
    }
    void memory()
    {
        const auto modules = memoryModules("S:x\nE:MEMORY_ARRAY_NUM_DEVICES=4\n"
                                           "E:MEMORY_DEVICE_0_PRESENT=0\nE:MEMORY_DEVICE_0_LOCATOR=DIMMA1\nE:MEMORY_DEVICE_0_TYPE=Unknown\n"
                                           "E:MEMORY_DEVICE_1_SIZE=8589934592\nE:MEMORY_DEVICE_1_LOCATOR=DIMMA2\nE:MEMORY_DEVICE_1_TYPE=DDR5\n"
                                           "E:MEMORY_DEVICE_1_SPEED_MTS=6000\nE:MEMORY_DEVICE_1_CONFIGURED_SPEED_MTS=5200\n"
                                           "E:MEMORY_DEVICE_1_MANUFACTURER=Maker\nE:MEMORY_DEVICE_1_FORM_FACTOR=DIMM\n");
        QCOMPARE(modules.size(), size_t(3));
        QCOMPARE(modules[0].name, std::string("DIMMA1"));
        QCOMPARE(modules[0].kind, std::string("memory-slot"));  // an empty place is not a module
        QCOMPARE(modules[1].kind, std::string("memory-module"));
        QCOMPARE(std::get<double>(modules[0].readings[0].value), 0.0);
        QCOMPARE(modules[1].name, std::string("DIMMA2"));
        QCOMPARE(std::get<double>(modules[1].readings[0].value), 8192.0 * 1024 * 1024);
        QCOMPARE(std::get<std::string>(modules[1].readings[1].value), std::string("DDR5"));
        QCOMPARE(std::get<std::string>(modules[1].readings[2].value), std::string("5200 MT/s"));
        QCOMPARE(std::get<std::string>(modules[1].readings[3].value), std::string("Maker"));
        QVERIFY(modules[1].readings[4].status == Status::Unsupported);  // no part number
        QCOMPARE(modules[2].kind, std::string("memory-hardware"));
        QCOMPARE(std::get<double>(modules[2].readings[0].value), 1.0);  // used
        QCOMPARE(std::get<double>(modules[2].readings[1].value), 4.0);  // positions
        QVERIFY(memoryModules("").empty());
        QVERIFY(memoryModules("E:MEMORY_DEVICE_99999999_SIZE=1\nE:MEMORY_DEVICE_=\nE:OTHER=1\n").empty());
    }
    void wifiRate()
    {
        // NL80211_ATTR_STA_INFO { TX_BITRATE { BITRATE32 = 5266 (526.6 Mbit/s) } }
        const std::array<unsigned char, 16> station{16, 0, 21, 0, 12, 0, 8, 0, 8, 0, 5, 0, 0x92, 0x14, 0, 0};
        QCOMPARE(stationBitRate(station).value_or(0), 526.6e6);
        for (std::size_t length = 0; length < station.size(); ++length)
            QVERIFY(!stationBitRate(std::span(station).first(length)));
    }
    void wifiTopSpeed()
    {
        // What an adapter says about one band: used as a client, Wi-Fi 6, 160 MHz, two streams with all speeds (MCS 0-11).
        const auto attribute = [](unsigned type, const std::vector<unsigned char> &content) {
            const std::size_t length = 4 + content.size();
            std::vector<unsigned char> out{static_cast<unsigned char>(length), 0, static_cast<unsigned char>(type), static_cast<unsigned char>(type >> 8)};
            out.insert(out.end(), content.begin(), content.end());
            out.resize((out.size() + 3) / 4 * 4);
            return out;
        };
        const auto join = [](std::initializer_list<std::vector<unsigned char>> parts) {
            std::vector<unsigned char> out;
            for (const auto &part : parts)
                out.insert(out.end(), part.begin(), part.end());
            return out;
        };
        const auto types = attribute(NL80211_BAND_IFTYPE_ATTR_IFTYPES, attribute(NL80211_IFTYPE_STATION, {}));
        const auto phy = attribute(NL80211_BAND_IFTYPE_ATTR_HE_CAP_PHY, {0x0c, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
        const std::vector<unsigned char> twoStreams{0xfa, 0xff, 0xfa, 0xff, 0xfa, 0xff, 0xfa, 0xff};
        const auto maps = attribute(NL80211_BAND_IFTYPE_ATTR_HE_CAP_MCS_SET, twoStreams);
        const auto answer = [&](const std::vector<unsigned char> &data) {
            return attribute(NL80211_ATTR_WIPHY_BANDS, attribute(1, attribute(NL80211_BAND_ATTR_IFTYPE_DATA, attribute(0, data))));
        };
        WifiAbility ability;
        const auto whole = answer(join({types, phy, maps}));
        addWifiAbility(whole, ability);
        QCOMPARE(ability.bitsPerSecond, 2402e6);
        QVERIFY(!ability.newer);
        addWifiAbility(answer(join({types, phy, maps, attribute(NL80211_BAND_IFTYPE_ATTR_EHT_CAP_PHY, {1, 0, 0, 0})})), ability);
        QVERIFY(ability.newer);  // Wi-Fi 7: nothing is worked out rather than too little
        for (std::size_t length = 0; length < whole.size(); ++length) {
            WifiAbility part;
            addWifiAbility(std::span(whole).first(length), part);
        }
    }
    void ethernetTopSpeed()
    {
        // Bit 5: 1000 Mbit/s; bit 47: 2500 Mbit/s.
        const std::array<std::uint32_t, 2> modes{1U << 5, 1U << (47 - 32)};
        QCOMPARE(fastestLinkMode(modes).value_or(0), 2500e6);
        QCOMPARE(fastestLinkMode(std::span(modes).first(1)).value_or(0), 1000e6);
        QVERIFY(!fastestLinkMode({}));
    }
    // Damaged input must never crash or read outside the text. The sanitizer build stops at the first wrong access.
    void randomInput()
    {
        std::mt19937 random(20261222);
        constexpr std::string_view kLikely = "0123456789 ()-:,\n\0\\x.@/appscopeservicecpu\x11\x22\x7f\xff";
        for (int round = 0; round < 100'000; ++round) {
            std::string text(random() % 120, '\0');
            for (char &c : text)
                c = random() % 4 == 0 ? static_cast<char>(random()) : kLikely[random() % kLikely.size()];
            (void)parseProcessStat("1 (" + text);
            (void)appIdFromCgroup(cgroupPath("0::/" + text));
            (void)appIdFromCgroup("/app-" + text + ".scope");
            (void)socketAddress(text);
            (void)parseCpuList(text);
            (void)parseBytes(text);
            text.insert(0, "\x11\x1b", 2);
            (void)memoryModules("E:MEMORY_DEVICE_0_" + text);
            (void)stationBitRate({reinterpret_cast<const unsigned char *>(text.data()), text.size()});
            WifiAbility ability;
            addWifiAbility({reinterpret_cast<const unsigned char *>(text.data()), text.size()}, ability);
            (void)usbAbility(text, 2);
            const std::string clean = cleanText(text, 50);
            QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
            const QString decoded = decoder(QByteArray::fromStdString(clean));
            Q_UNUSED(decoded)
            QVERIFY(!decoder.hasError() && !clean.contains('\0'));
        }
    }
};
QTEST_APPLESS_MAIN(TestBase)
#include "test_base.moc"
