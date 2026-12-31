#include "helper/polkit_authorizer.h"

#include "bus/log.h"

namespace argussweep {
namespace {

constexpr std::uint32_t kAllowPasswordWindow = 1;
constexpr std::uint64_t kAnswerMicroseconds = 115'000'000;  // a little less than the app waits
constexpr std::size_t kMostQuestions = 16;                  // open password windows at the same time, from all users

}  // namespace

void PolkitAuthorizer::ask(sd_bus_message* call, const char* action, std::function<void(Verdict)> answer)
{
    if (questions_.size() >= kMostQuestions)
        return answer(Verdict::Failed);
    sd_bus_message* raw = nullptr;
    check(sd_bus_message_new_method_call(bus_, &raw, "org.freedesktop.PolicyKit1", "/org/freedesktop/PolicyKit1/Authority",
                                         "org.freedesktop.PolicyKit1.Authority", "CheckAuthorization"),
          "polkit question");
    const MessagePtr question(raw);
    // The bus itself vouches for the sender's name. A process ID could be reused while the window is open.
    const std::uint32_t flags = sd_bus_message_get_allow_interactive_authorization(call) > 0 ? kAllowPasswordWindow : 0;
    check(sd_bus_message_append(raw, "(sa{sv})sa{ss}us", "system-bus-name", 1, "name", "s", sd_bus_message_get_sender(call), action, 0, flags, ""),
          "polkit question");
    Question& entry = questions_.emplace_back(Question{this, std::move(answer), nullptr});
    sd_bus_slot* slot = nullptr;
    if (const int result = sd_bus_call_async(bus_, &slot, raw, &PolkitAuthorizer::answered, &entry, kAnswerMicroseconds); result < 0) {
        questions_.pop_back();
        throw BusError("ask polkit", -result);
    }
    entry.slot.reset(slot);
}

int PolkitAuthorizer::answered(sd_bus_message* reply, void* data, sd_bus_error*)
{
    auto& entry = *static_cast<Question*>(data);
    // Everything except a clear "yes" is a no.
    Verdict verdict = Verdict::Failed;
    int allowed = 0, challenge = 0;
    if (sd_bus_message_is_method_error(reply, nullptr) > 0) {
        log::error("polkit: {}", sd_bus_message_get_error(reply)->message);
    } else if (sd_bus_message_enter_container(reply, SD_BUS_TYPE_STRUCT, "bba{ss}") > 0 && sd_bus_message_read(reply, "bb", &allowed, &challenge) > 0) {
        verdict = allowed != 0 ? Verdict::Allowed : Verdict::Denied;
        const char *key = nullptr, *value = nullptr;
        if (allowed == 0 && sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "{ss}") > 0)
            while (sd_bus_message_read(reply, "{ss}", &key, &value) > 0)
                if (std::string_view(key) == "polkit.dismissed")
                    verdict = Verdict::Cancelled;
    }
    const auto answer = std::move(entry.answer);
    entry.owner->questions_.remove_if([&](const Question& other) { return &other == &entry; });
    answer(verdict);
    return 0;
}

}  // namespace argussweep
