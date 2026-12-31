// The helper's interface with a stand-in for polkit, on the bus of the test. Never installed.
// The first argument says what the "person" does: allow, deny or cancel.
#include "bus/bus.h"
#include "helper/helper_service.h"
#include "product.h"

#include <cstdlib>
#include <string_view>

namespace {

// Nothing starts this stand-in again, so it must outlast the longest test.
constexpr unsigned kIdleSeconds = 900;

class TestAuthorizer final : public argussweep::Authorizer {
public:
    explicit TestAuthorizer(argussweep::Verdict verdict) : verdict_(verdict) {}
    // Like the installed policy: the hardware readings need no password, whatever the person would answer.
    void ask(sd_bus_message*, const char* action, std::function<void(argussweep::Verdict)> answer) override
    {
        answer(std::string_view(action) == argussweep::product::kActionHardware ? argussweep::Verdict::Allowed : verdict_);
    }

private:
    argussweep::Verdict verdict_;
};

}  // namespace

int main(int argc, char** argv)
{
    using namespace argussweep;
    const std::string_view wish = argc > 1 ? argv[1] : "deny";
    const EventPtr event = makeEventLoop();
    sd_bus* raw = nullptr;
    check(sd_bus_open_user(&raw), "session bus");
    const BusPtr bus(raw);
    TestAuthorizer authorizer(wish == "allow" ? Verdict::Allowed : wish == "cancel" ? Verdict::Cancelled : Verdict::Denied);
    IdleTimer idle(event.get(), kIdleSeconds);
    SystemPaths paths;  // ARGUSSWEEP_TEST_SYS: a made-up /sys, to look at pages with firmware readings
    if (const char* sys = std::getenv("ARGUSSWEEP_TEST_SYS"))
        paths.sys = sys;
    const HelperService service(bus.get(), authorizer, idle, paths);
    return runEventLoop(event.get(), bus.get(), product::kHelperName);
}
