// What the answers of BlueZ are turned into. No radio is needed.
#include "service/bluez.h"
#include "tests/fixture.h"

using namespace argussweep;

class TestBluetooth : public QObject {
    Q_OBJECT
private:
    using Texts = std::vector<std::string>;
    static BluezObject adapter()
    {
        return {"/org/bluez/hci0", "org.bluez.Adapter1",
                {{"Powered", true}, {"Discoverable", false}, {"Pairable", true}, {"Version", std::uint64_t{11}}, {"Address", std::string("00:11:22:33:44:55")},
                 {"UUIDs", Texts{"0000110a-0000-1000-8000-00805f9b34fb", "0000110e-0000-1000-8000-00805f9b34fb", "0000110c-0000-1000-8000-00805f9b34fb", "strange", ""}}}};
    }
    static BluezObject device(const std::string &name, bool paired, bool connected)
    {
        return {"/org/bluez/hci0/" + name, "org.bluez.Device1",
                {{"Alias", name}, {"Paired", paired}, {"Connected", connected}, {"Icon", std::string("audio-headset")}, {"Adapter", std::string("/org/bluez/hci0")}}};
    }

private Q_SLOTS:
    void nothing()
    {
        QVERIFY(bluetoothDevices({}).empty());
        const auto bare = bluetoothDevices({{"/org/bluez/hci0", "org.bluez.Adapter1", {}}, {"", "org.bluez.Device1", {{"Connected", true}}}});
        QCOMPARE(bare.size(), size_t(2));  // properties that are missing are no reason to fail
        QCOMPARE(find(bare, "bluetooth-adapter:hci0", MetricId::BluetoothVersion)->status, Status::Unsupported);
        QCOMPARE(bare[1].name, std::string("Bluetooth device"));
    }
    void adapterAndDevices()
    {
        const auto devices = bluetoothDevices({adapter(), device("known", true, false), device("nearby", false, false), device("music", true, true)});
        QCOMPARE(devices.size(), size_t(3));  // a device that is only nearby is not listed
        const auto fact = [&](MetricId metric) { return find(devices, "bluetooth-adapter:hci0", metric); };
        QCOMPARE(devices[0].kind, std::string("bluetooth-adapter"));
        QCOMPARE(text(fact(MetricId::BluetoothPower)), std::string("On"));
        QCOMPARE(number(fact(MetricId::BluetoothPaired)), 2.0);
        QCOMPARE(number(fact(MetricId::BluetoothConnected)), 1.0);
        QCOMPARE(text(fact(MetricId::BluetoothVersion)), std::string("5.2"));
        QCOMPARE(text(fact(MetricId::BluetoothDiscoverable)), std::string("No"));
        QCOMPARE(text(fact(MetricId::BluetoothServices)), std::string("Music source, Remote control"));
        QCOMPARE(devices[1].name, std::string("music"));  // connected ones come first
        QCOMPARE(devices[1].kind, std::string("bluetooth"));
        QCOMPARE(devices[1].parent, devices[0].id);
        QCOMPARE(devices[2].kind, std::string("bluetooth-paired"));
        QVERIFY(!devices[1].id.contains("music"));  // the path has the device's address in it
        QCOMPARE(text(find(devices, devices[1].id, MetricId::DeviceType)), std::string("headset"));
        QCOMPARE(find(devices, devices[1].id, MetricId::BatteryCharge)->status, Status::Unsupported);
        QCOMPARE(find(devices, devices[1].id, MetricId::BluetoothCodec)->status, Status::Unsupported);
    }
    void soundAndBattery_data()
    {
        QTest::addColumn<int>("number");
        QTest::addColumn<QByteArray>("configuration");
        QTest::addColumn<QByteArray>("name");
        QTest::newRow("SBC") << 0 << QByteArray() << QByteArray("SBC");
        QTest::newRow("AAC") << 2 << QByteArray() << QByteArray("AAC");
        QTest::newRow("LDAC") << 255 << QByteArray("\x2d\x01\0\0\xaa\0\x04", 7) << QByteArray("LDAC");
        QTest::newRow("cut short") << 255 << QByteArray("\x2d\x01", 2) << QByteArray("Codec of the maker");
        QTest::newRow("unknown") << 77 << QByteArray() << QByteArray("(no text)");
    }
    void soundAndBattery()
    {
        QFETCH(int, number);
        QFETCH(QByteArray, configuration);
        QFETCH(QByteArray, name);
        const std::vector<std::uint8_t> bytes(configuration.cbegin(), configuration.cend());
        const auto devices = bluetoothDevices({device("music", true, true), {"/org/bluez/hci0/music", "org.bluez.Battery1", {{"Percentage", std::uint64_t{80}}}},
                                               {"/org/bluez/hci0/music/fd1", "org.bluez.MediaTransport1",
                                                {{"Device", std::string("/org/bluez/hci0/music")}, {"UUID", std::string("0000110b-0000-1000-8000-00805f9b34fb")},
                                                 {"Codec", std::uint64_t(number)}, {"Configuration", bytes}}}});
        QCOMPARE(devices.size(), size_t(1));
        QCOMPARE(::number(&devices[0].readings.back()), 80.0);
        QCOMPARE(text(find(devices, devices[0].id, MetricId::BluetoothProfile)), std::string("Music output"));
        QCOMPARE(QByteArray::fromStdString(text(find(devices, devices[0].id, MetricId::BluetoothCodec))), name);
    }
    void traffic()
    {
        BluetoothTraffic traffic;
        QCOMPARE(traffic.update(std::nullopt, 1)[0].status, Status::Unsupported);
        QCOMPARE(traffic.update(BluetoothCounters{100, 50}, 2)[0].status, Status::Waiting);
        const auto readings = traffic.update(BluetoothCounters{300, 50}, 4);
        QCOMPARE(number(&readings[0]), 100.0);
        QCOMPARE(number(&readings[1]), 0.0);
        QCOMPARE(number(&readings[2]), 300.0);
        QCOMPARE(traffic.update(BluetoothCounters{5, 60}, 5)[0].status, Status::Waiting);  // the counter started again
    }
    void askingTheRadioNeverFails()
    {
        (void)bluetoothCounters(0);  // whatever this computer has
        QVERIFY(!bluetoothCounters(60000).has_value());
    }
};
QTEST_APPLESS_MAIN(TestBluetooth)
#include "test_bluetooth.moc"
