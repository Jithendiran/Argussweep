// Reads the topics someone is looking at, and keeps the latest result for everyone who asks.
#pragma once
#include "core/collector.h"
#include "core/process/table.h"

#include <array>
#include <memory>
#include <span>
#include <vector>

namespace argussweep {

struct TopicTiming {
    std::uint64_t samples = 0;
    double lastMs = 0;
    double longestMs = 0;
};

class Sampler {
public:
    Sampler(const SystemPaths& paths, std::vector<std::unique_ptr<Collector>> collectors, unsigned cpuThreads);

    void sample(TopicSet topics);  // topics left out since the last call are put to rest
    [[nodiscard]] std::uint64_t sequence() const noexcept { return sequence_; }
    // The devices of the last sample of a topic.
    [[nodiscard]] const std::vector<Device>& devices(Topic topic) const noexcept { return devices_[index(topic)]; }
    [[nodiscard]] const std::vector<ProcessSample>& processes() const noexcept { return processes_.last(); }
    // How long reading a topic takes.
    [[nodiscard]] const TopicTiming& timing(Topic topic) const noexcept { return timings_[index(topic)]; }

private:
    // The place of a topic in the arrays below.
    static constexpr std::size_t index(Topic topic) noexcept { return static_cast<std::size_t>(topic); }
    // Does the work and notes how long it took.
    template <typename Work>
    void timed(Topic topic, Work work);

    std::vector<std::unique_ptr<Collector>> collectors_;
    ProcessTable processes_;
    std::array<std::vector<Device>, kTopicCount> devices_;
    std::array<TopicTiming, kTopicCount> timings_{};
    TopicSet active_;
    std::uint64_t sequence_ = 0;
};

// Seconds on a clock that is never set back. Includes time asleep, so a rate across a suspend is recognised as too old.
[[nodiscard]] double steadySeconds() noexcept;

}  // namespace argussweep
