// Decides whether the sender of a call may do something. An interface, so that tests need no administrator.
#pragma once
#include <functional>
#include <systemd/sd-bus.h>

namespace argussweep {

enum class Verdict { Allowed, Denied, Cancelled, Failed };

class Authorizer {
public:
    virtual ~Authorizer() = default;
    // Answers later, once: the person may still have to type a password. `call` stays valid only during this function.
    virtual void ask(sd_bus_message* call, const char* action, std::function<void(Verdict)> answer) = 0;
};

}  // namespace argussweep
