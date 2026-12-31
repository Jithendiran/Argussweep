// Which programs use this service, and the moment each of them leaves the bus, however it ended.
#pragma once
#include "bus/bus.h"

#include <functional>
#include <map>
#include <string>

namespace argussweep {

class ClientWatch {
public:
    using Left = std::function<void(const std::string& client)>;
    // `bus` must outlive this object. `left` is called once for each client that is gone, after it was forgotten here.
    ClientWatch(sd_bus* bus, Left left) : bus_(bus), left_(std::move(left)) {}
    ClientWatch(const ClientWatch&) = delete;
    ClientWatch& operator=(const ClientWatch&) = delete;

    // Starts watching the sender of `call`, when it is not watched yet. False: it has left already, or there is no sender.
    bool add(sd_bus_message* call);
    [[nodiscard]] bool empty() const noexcept { return clients_.empty(); }

private:
    // The bus says a watched client is gone: forgets it and calls `left`.
    static int nameLost(sd_bus_message* signal, void* self, sd_bus_error* error) noexcept;

    sd_bus* bus_;
    Left left_;
    std::map<std::string, SlotPtr, std::less<>> clients_;
};

}  // namespace argussweep
