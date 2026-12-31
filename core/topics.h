// What a client can ask for. Only the topics someone is looking at are read. The list itself is core/topics.def.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace argussweep {

enum class Topic : std::uint8_t {
#define ARGUSSWEEP_TOPIC(name, text) name,
#include "core/topics.def"
#undef ARGUSSWEEP_TOPIC
};

inline constexpr std::size_t kTopicCount = 0
#define ARGUSSWEEP_TOPIC(name, text) +1
#include "core/topics.def"
#undef ARGUSSWEEP_TOPIC
    ;

// The public name of a topic, as used on D-Bus.
[[nodiscard]] std::string_view topicName(Topic topic) noexcept;
// The topic with this public name; nothing when there is none.
[[nodiscard]] std::optional<Topic> topicFromName(std::string_view name) noexcept;

// Any number of topics, as one number: cheap to copy, to join and to compare.
class TopicSet {
public:
    // Adds one topic.
    constexpr void add(Topic topic) noexcept { bits_ |= bit(topic); }
    // Adds all topics of another set.
    constexpr void add(TopicSet other) noexcept { bits_ |= other.bits_; }
    // Whether a topic is in the set.
    [[nodiscard]] constexpr bool has(Topic topic) const noexcept { return (bits_ & bit(topic)) != 0; }
    // Whether there is no topic at all.
    [[nodiscard]] constexpr bool empty() const noexcept { return bits_ == 0; }
    constexpr bool operator==(const TopicSet&) const noexcept = default;

private:
    // The bit that stands for a topic.
    static constexpr std::uint32_t bit(Topic topic) noexcept { return 1U << static_cast<unsigned>(topic); }
    static_assert(kTopicCount <= 32, "one bit for each topic: use a wider number");
    std::uint32_t bits_ = 0;
};

}  // namespace argussweep
