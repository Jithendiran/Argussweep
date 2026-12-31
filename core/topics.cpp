#include "core/topics.h"

#include <algorithm>
#include <array>

namespace argussweep {
namespace {

constexpr std::array<std::string_view, kTopicCount> kNames{
#define ARGUSSWEEP_TOPIC(name, text) text,
#include "core/topics.def"
#undef ARGUSSWEEP_TOPIC
};

}  // namespace

std::string_view topicName(Topic topic) noexcept { return kNames[static_cast<std::size_t>(topic)]; }

std::optional<Topic> topicFromName(std::string_view name) noexcept
{
    const auto found = std::ranges::find(kNames, name);
    if (found == kNames.end())
        return std::nullopt;
    return static_cast<Topic>(found - kNames.begin());
}

}  // namespace argussweep
