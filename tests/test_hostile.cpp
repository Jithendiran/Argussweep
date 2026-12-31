// What a hostile program, drive, firmware or service could send. Random damage to real samples: nothing may crash, read
// outside its text or produce text that is not clean. Run with the memory and undefined-behaviour checkers.
#include "client/types.h"
#include "core/base/parse.h"
#include "core/base/pci_names.h"
#include "core/base/wifi.h"
#include "core/collectors/collectors.h"
#include "core/collectors/link.h"
#include "core/collectors/privileged.h"
#include "core/process/app_id.h"
#include "core/process/control.h"
#include "core/process/handle.h"
#include "core/process/lists.h"

#include <QDBusArgument>
#include <QElapsedTimer>
#include <QStringDecoder>
#include <QTemporaryDir>
#include <QTest>
#include <array>
#include <random>

using namespace std::string_literals;
using namespace argussweep;

namespace {

constexpr int kMsPerSample = 700;
constexpr std::array kSpecial{'\0', '\n', ' ', '(', ')', ':', '-', ',', '/', '\\', '<', '%', '\x7f', '\x80', '\xc2', '\xe2', '\xf4', '\xff', '9'};

class Damage {
public:
    std::string operator()(std::string text)
    {
        for (int i = pick(1, 6); i > 0; --i) {
            if (text.empty())
                text = " ";
            const std::size_t at = pick(0, int(text.size()) - 1);
            switch (pick(0, 5)) {
            case 0: text[at] = char(pick(0, 255)); break;
            case 1: text[at] = kSpecial[pick(0, int(kSpecial.size()) - 1)]; break;
            case 2: text.resize(at); break;
            case 3: text.insert(at, text.substr(at, pick(1, 40))); break;
            case 4: text.erase(at, pick(1, 20)); break;
            default: text.insert(at, std::string(pick(1, 60), kSpecial[pick(0, int(kSpecial.size()) - 1)])); break;
            }
        }
        return text;
    }
    std::size_t pick(int from, int to) { return std::size_t(std::uniform_int_distribution(from, to)(m_random)); }

private:
    std::mt19937 m_random{20261222};  // the same every time, so that a fault can be repeated
};

// Valid UTF-8 without control characters or characters that turn the order of text around.
bool isClean(const std::string &text)
{
    QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString decoded = decoder(QByteArrayView(text.data(), qsizetype(text.size())));
    return !decoder.hasError() && std::ranges::none_of(decoded, [](QChar c) {
        return c < u' ' || (c >= u'\x7f' && c < u'\xa0') || (c >= u'\u2028' && c <= u'\u202e') || (c >= u'\u2066' && c <= u'\u2069');
    });
}

}  // namespace

class TestHostile : public QObject {
    Q_OBJECT
    Damage m_damage;

    // Until the time is over: with the checkers that is some ten thousand damaged samples.
    void damage(const std::string &sample, const std::function<void(const std::string &)> &use)
    {
        QElapsedTimer time;
        time.start();
        int runs = 0;
        for (; time.elapsed() < kMsPerSample; ++runs) {
            // On the heap and without spare room, so that reading one byte too far is noticed.
            const std::string text = m_damage(sample);
            const auto exact = std::make_unique<char[]>(text.size());
            std::ranges::copy(text, exact.get());
            use(text);
            (void)cleanText({exact.get(), text.size()}, 64);
        }
        QVERIFY(runs > 100);
    }

private Q_SLOTS:
    void names()
    {
        damage("evil \xE2\x80\xAEgpj.exe <img src='http://x/'> \xF0\x9F\x98\x80 \xC2\x85", [](const std::string &text) {
            for (const std::size_t limit : {std::size_t(1), std::size_t(15), std::size_t(4096)})
                QVERIFY(isClean(cleanText(text, limit)));
            QVERIFY(isClean(cleanText(unescape(text), 4096)));
            QVERIFY(isClean(openedText(text)));
            QVERIFY(isClean(cleanText(appIdFromCgroup(cgroupPath(text)), 4096)));
        });
        QCOMPARE(cleanText("a\xE2\x80\xAE" "b", 64), std::string("a\xEF\xBF\xBD" "b"));
    }
    void processes()
    {
        damage("123 (a) b) S 1 2 3 4 5 4194304 6 7 8 9 10 11 12 13 20 -5 7 0 99999 1000 200 18446744073709551615 1 1 0 0 0 0 0 0 0 0 0 0 17 3 0 0",
               [](const std::string &text) { (void)parseProcessStat(text); });
        damage("0::/user.slice/user-1000.slice/user@1000.service/app.slice/app-org.kde.dolphin\\x2d1@abc.service\n",
               [](const std::string &text) { (void)appIdFromCgroup(cgroupPath(text)); });
        damage("Name:\tx\nVmRSS:\t  1234 kB\nVmSwap:\t18446744073709551615 kB\n", [](const std::string &text) {
            (void)parseBytes(findField(text, "VmRSS").value_or(""));
            (void)parseBytes(findField(text, "VmSwap").value_or(""));
        });
    }
    void requests()
    {
        damage("0-3,6,1023,4294967295", [](const std::string &text) { (void)parseCpuList(text); });
        damage("force-quit", [](const std::string &text) { (void)processActionFromName(text), (void)processListFromName(text); });
        QVERIFY(!parseCpuList("0-4294967295"));  // must not count that far
    }
    void hardware()
    {
        damage("E:MEMORY_ARRAY_NUM_DEVICES=2\nE:MEMORY_DEVICE_0_PRESENT=0\nE:MEMORY_DEVICE_1_SIZE=8589934592\nE:MEMORY_DEVICE_1_LOCATOR=DIMM 1\n",
               [](const std::string &text) {
                   for (const Device &module : memoryModules(text))
                       QVERIFY(isClean(module.name));
               });
        damage(std::string("\x10\x00\x15\x00\x0c\x00\x08\x00\x08\x00\x05\x00\x92\x14\x00\x00", 16), [](const std::string &text) {
            const auto exact = std::make_unique<unsigned char[]>(text.size());
            std::ranges::copy(text, exact.get());
            (void)stationBitRate({exact.get(), text.size()});
            WifiAbility ability;
            addWifiAbility({exact.get(), text.size()}, ability);
        });
        damage(std::string("\x05\x0f\x16\x00\x02\x07\x10\x02\x02\x00\x00\x00\x0a\x10\x03\x00\x0e\x00\x01\x0a\xff\x07", 22),
               [](const std::string &text) { (void)usbAbility(text, 2); });
        damage("slabinfo - version: 2.1\n# name\ndentry 100 200 192 21 1 : tunables 0 0 0 : slabdata 10 10 0\nx y z\n",
               [](const std::string &text) { (void)largestKernelCaches(text, 4096); });
        damage("0100007F:1F90", [](const std::string &text) { (void)socketAddress(text); });
        damage("0000000000000000FFFF00000100007F:0050", [](const std::string &text) { (void)socketAddress(text); });
    }
    void nameLists()
    {
        QTemporaryDir folder;
        const std::string file = folder.filePath(QStringLiteral("ids")).toStdString();
        const auto writeAnd = [&](const std::function<void()> &use) {
            return [&file, use](const std::string &text) {
                QFile out(QString::fromStdString(file));
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(text.data(), qsizetype(text.size()));
                out.close();
                use();
            };
        };
        damage("1002  Advanced Micro Devices\n\t15bf  Phoenix1 [Radeon 740M]\n\t\t1 2 x\nC 03  Display\n", writeAnd([&] { (void)pciName(file, "0x1002", "0x15bf"); }));
        damage("15BF,\tC8,\tAMD Radeon 740M Graphics\n15BF,\tC9,\tAMD Radeon 780M\n",
               writeAnd([&] { (void)amdGraphicsName(file, "0x15bf", "0xc8", "AMD Ryzen 5 w/ Radeon 740M Graphics"); }));
    }
    // A service that answers with something else than it should.
    void wrongReplies()
    {
        QDBusArgument numbers;
        numbers.beginArray(QMetaType::fromType<int>());
        numbers << 1 << 2 << 3;
        numbers.endArray();
        const QList<QVariant> wrong{{}, 42, QStringLiteral("text"), QStringList{QStringLiteral("a")}, QVariantMap{{QStringLiteral("a"), 1}}, QVariant::fromValue(numbers), QVariant::fromValue(QDBusArgument())};
        for (const QVariant &value : wrong) {
            QVERIFY(client::readArray<client::Device>(value).isEmpty());
            QVERIFY(client::readArray<client::Process>(value).isEmpty());
            QVERIFY(client::readArray<client::Reading>(value).isEmpty());
            QVERIFY(client::readArray<client::MetricInfo>(value).isEmpty());
            QVERIFY(client::readArray<QStringList>(value).isEmpty());
        }
    }
};

QTEST_GUILESS_MAIN(TestHostile)
#include "test_hostile.moc"
