#include "bus/client_watch.h"

#include "bus/log.h"

namespace argussweep {
namespace {

constexpr char kBus[] = "org.freedesktop.DBus", kBusPath[] = "/org/freedesktop/DBus";

// Asks the bus itself, which always answers at once.
bool isThere(sd_bus* bus, const char* client)
{
    sd_bus_message* raw = nullptr;
    check(sd_bus_call_method(bus, kBus, kBusPath, kBus, "NameHasOwner", nullptr, &raw, "s", client), "look for the client");
    const MessagePtr reply(raw);
    int there = 0;
    check(sd_bus_message_read(raw, "b", &there), "look for the client");
    return there != 0;
}

}  // namespace

bool ClientWatch::add(sd_bus_message* call)
{
    const char* const sender = sd_bus_message_get_sender(call);
    if (sender == nullptr)
        return false;
    const std::string client(sender);
    if (clients_.contains(client))
        return true;
    // Only the message that this one client's name has no owner any more (third text empty).
    const std::string rule = "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',"
                             "member='NameOwnerChanged',arg0='" + client + "',arg2=''";
    sd_bus_slot* raw = nullptr;
    check(sd_bus_add_match(bus_, &raw, rule.c_str(), &ClientWatch::nameLost, this), "watch the client");
    SlotPtr slot(raw);
    // It may have ended before the watch was set: then the message would never come, and the service would never end.
    if (!isThere(bus_, sender))
        return false;
    clients_.emplace(client, std::move(slot));
    return true;
}

int ClientWatch::nameLost(sd_bus_message* signal, void* data, sd_bus_error* error) noexcept
{
    return guarded(signal, error, [&] {
        auto& self = *static_cast<ClientWatch*>(data);
        const char* name = nullptr;
        check(sd_bus_message_read(signal, "s", &name), "client name");
        const std::string client(name);
        if (self.clients_.erase(client) == 0)
            return 0;
        log::debug("{} left", client);
        self.left_(client);
        return 0;
    });
}

}  // namespace argussweep
