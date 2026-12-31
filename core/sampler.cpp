#include "core/sampler.h"

#include <algorithm>
#include <ctime>

namespace argussweep {

double steadySeconds() noexcept
{
    timespec now{};
    ::clock_gettime(CLOCK_BOOTTIME, &now);
    return static_cast<double>(now.tv_sec) + static_cast<double>(now.tv_nsec) * 1e-9;
}

Sampler::Sampler(const SystemPaths& paths, std::vector<std::unique_ptr<Collector>> collectors, unsigned cpuThreads)
    : collectors_(std::move(collectors)), processes_(paths, cpuThreads)
{
}

template <typename Work>
void Sampler::timed(Topic topic, Work work)
{
    const double start = steadySeconds();
    work(start);
    TopicTiming& timing = timings_[index(topic)];
    timing.lastMs = (steadySeconds() - start) * 1000.0;
    timing.longestMs = std::max(timing.longestMs, timing.lastMs);
    ++timing.samples;
}

void Sampler::sample(TopicSet topics)
{
    for (const auto& collector : collectors_) {
        const Topic topic = collector->topic();
        if (topics.has(topic)) {
            timed(topic, [&](double now) { devices_[index(topic)] = collector->collect(now); });
        } else if (active_.has(topic)) {
            collector->rest();
            devices_[index(topic)] = {};  // give the memory back; old values must not look current later
        }
    }
    active_ = topics;
    // With the list of processes only: it is a figure of each of them, not a list of its own.
    processes_.countMemoryReads(topics.has(Topic::Processes) && topics.has(Topic::MemoryReads));
    if (topics.has(Topic::Processes))
        timed(Topic::Processes, [&](double now) { (void)processes_.scan(now); });
    ++sequence_;
}

}  // namespace argussweep
