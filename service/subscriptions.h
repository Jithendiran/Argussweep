// Who is looking at what, and how often it must be read for them.
#pragma once
#include "core/topics.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace argussweep {

class Subscriptions {
public:
    // Returns the interval really used: the wish, kept inside the limits.
    std::uint32_t set(const std::string& client, std::uint32_t intervalMs, TopicSet topics);
    // Forgets a client; one that is not known is no error.
    void remove(const std::string& client);

    [[nodiscard]] std::size_t size() const noexcept { return clients_.size(); }
    [[nodiscard]] bool empty() const noexcept { return clients_.empty(); }
    [[nodiscard]] std::uint32_t intervalMs() const noexcept;  // of the fastest client
    [[nodiscard]] TopicSet topics() const noexcept;           // of all clients together

    // Calls `visit` with the bus name of every client.
    template <typename Visit>
    void forEachClient(Visit visit) const
    {
        for (const auto& [name, wish] : clients_)
            visit(name);
    }

private:
    struct Wish {
        std::uint32_t intervalMs;
        TopicSet topics;
    };
    std::map<std::string, Wish> clients_;
};

}  // namespace argussweep
