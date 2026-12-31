// Asks polkit, which shows the system's own password window when needed.
#pragma once
#include "bus/bus.h"
#include "helper/authorizer.h"

#include <list>

namespace argussweep {

class PolkitAuthorizer final : public Authorizer {
public:
    explicit PolkitAuthorizer(sd_bus* bus) : bus_(bus) {}
    void ask(sd_bus_message* call, const char* action, std::function<void(Verdict)> answer) override;

private:
    struct Question {
        PolkitAuthorizer* owner;
        std::function<void(Verdict)> answer;
        SlotPtr slot;
    };
    // polkit has decided: hands the verdict on. No clear yes counts as a no.
    static int answered(sd_bus_message* reply, void* question, sd_bus_error*);

    sd_bus* bus_;
    std::list<Question> questions_;  // a list: addresses stay the same while others come and go
};

}  // namespace argussweep
