#include "service/subscriptions.h"

#include "core/constants.h"

#include <algorithm>

namespace argussweep {

std::uint32_t Subscriptions::set(const std::string& client, std::uint32_t intervalMs, TopicSet topics)
{
    const std::uint32_t allowed = std::clamp(intervalMs, kMinIntervalMs, kMaxIntervalMs);
    clients_.insert_or_assign(client, Wish{allowed, topics});
    return allowed;
}

void Subscriptions::remove(const std::string& client) { clients_.erase(client); }

std::uint32_t Subscriptions::intervalMs() const noexcept
{
    std::uint32_t fastest = kMaxIntervalMs;
    for (const auto& [name, wish] : clients_)
        fastest = std::min(fastest, wish.intervalMs);
    return fastest;
}

TopicSet Subscriptions::topics() const noexcept
{
    TopicSet all;
    for (const auto& [name, wish] : clients_)
        all.add(wish.topics);
    return all;
}

}  // namespace argussweep
