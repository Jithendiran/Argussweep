// argussweep-helper: the only part that runs as administrator. Started by D-Bus when needed, ends when unused.
#include "bus/bus.h"
#include "bus/log.h"
#include "helper/helper_service.h"
#include "helper/polkit_authorizer.h"
#include "product.h"

#include <cstdlib>

namespace {

constexpr std::uint64_t kIdleSeconds = 150;  // longer than a password window may stay open

// Connects to the system bus and works until nobody has used the helper for a while.
int run()
{
    using namespace argussweep;
    const SystemPaths paths;
    const EventPtr event = makeEventLoop();
    sd_bus* raw = nullptr;
    check(sd_bus_open_system(&raw), "system bus");
    const BusPtr bus(raw);
    PolkitAuthorizer authorizer(bus.get());
    IdleTimer idle(event.get(), kIdleSeconds);
    const HelperService service(bus.get(), authorizer, idle, paths);
    return runEventLoop(event.get(), bus.get(), product::kHelperName);
}

}  // namespace

int main()
{
    try {
        return run();
    } catch (const std::exception& failure) {
        argussweep::log::error("{}", failure.what());
        return EXIT_FAILURE;
    }
}
