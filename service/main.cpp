// argussweepd: reads the computer for the signed-in user. Started by D-Bus when an app asks, ends when no one does.
#include "bus/bus.h"
#include "bus/log.h"
#include "core/collectors/collectors.h"
#include "product.h"
#include "service/bluetooth_devices.h"
#include "service/drive_health.h"
#include "service/media_streams.h"
#include "service/monitor_service.h"
#include "service/systemd_units.h"

#include <cstdlib>
#include <thread>
#include <unistd.h>

namespace {

constexpr std::uint64_t kIdleSeconds = 20;

// Connects to the session bus and works until nobody is subscribed any more.
int run()
{
    using namespace argussweep;
    const SystemPaths paths;
    const EventPtr event = makeEventLoop();
    sd_bus* raw = nullptr;
    check(sd_bus_open_user(&raw), "session bus");
    const BusPtr bus(raw);

    auto collectors = makeHardwareCollectors(paths);
    collectors.push_back(std::make_unique<MediaStreams>());
    collectors.push_back(std::make_unique<BluetoothDevices>(event.get()));
    collectors.push_back(std::make_unique<DriveHealth>(event.get()));
    collectors.push_back(std::make_unique<SystemdUnits>(event.get(), bus.get(), paths));
    Sampler sampler(paths, std::move(collectors), std::thread::hardware_concurrency());
    IdleTimer idle(event.get(), kIdleSeconds);
    const MonitorService service(event.get(), bus.get(), sampler, idle, paths.proc);
    return runEventLoop(event.get(), bus.get(), product::kServiceName);
}

}  // namespace

int main()
{
    if (::geteuid() == 0) {
        argussweep::log::error("do not run this service as administrator; {} is for that", argussweep::product::kHelperName);
        return EXIT_FAILURE;
    }
    try {
        return run();
    } catch (const std::exception& failure) {
        argussweep::log::error("{}", failure.what());
        return EXIT_FAILURE;
    }
}
