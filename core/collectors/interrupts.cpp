#include "core/collectors/interrupts.h"

#include "core/base/parse.h"
#include "core/collectors/common.h"
#include "core/constants.h"

#include <algorithm>
#include <cctype>

namespace argussweep {
namespace {

constexpr std::size_t kMostSources = 12;

// "IR-PCI-MSIX-0000:02:00.0  1-edge  nvme0q1" -> "nvme0q1"; "Local timer interrupts" stays as it is.
std::string sourceName(std::string_view key, std::string_view rest)
{
    rest = trim(rest);
    if (!key.empty() && std::isdigit(static_cast<unsigned char>(key.front())) != 0) {
        std::string_view owners = rest;
        (void)nextWord(owners);                            // the controller
        const std::string_view line = nextWord(owners);  // its line: "1-edge" or "10"
        if (!line.empty() && std::isdigit(static_cast<unsigned char>(line.front())) != 0 && !trim(owners).empty())
            rest = trim(owners);
    }
    return cleanText(rest.empty() ? key : rest, 128);
}

}  // namespace

std::vector<Device> InterruptSources::update(std::string_view text, double nowSeconds)
{
    // The first line names the processor threads that are switched on: "CPU0  CPU1  CPU4".
    std::vector<std::string> threads;
    std::string_view header = nextLine(text);
    for (std::string_view word = nextWord(header); !word.empty(); word = nextWord(header))
        threads.emplace_back(word.starts_with("CPU") ? word.substr(3) : word);

    struct Source {
        std::string id, name, thread;
        double rate = 0;
    };
    std::vector<Source> sources;
    std::map<std::string, Counts, std::less<>> now;
    const double elapsed = nowSeconds - beforeTime_;
    const bool fresh = !before_.empty() && elapsed > 0 && elapsed <= kMaxRateGapSeconds;
    double all = 0;
    while (!text.empty()) {
        std::string_view line = nextLine(text);
        std::string_view key = nextWord(line);
        if (!key.ends_with(':'))
            continue;
        key.remove_suffix(1);
        Counts counts;
        counts.reserve(threads.size());
        while (counts.size() < threads.size()) {
            std::string_view ahead = line;
            const auto count = parseNumber<std::uint64_t>(nextWord(ahead));
            if (!count)
                break;  // "ERR" and "MIS" have one number for the whole computer
            counts.push_back(*count);
            line = ahead;
        }
        const auto before = before_.find(key);
        if (fresh && before != before_.end() && before->second.size() == counts.size()) {
            double sum = 0, most = 0;
            std::size_t busiest = 0;
            for (std::size_t i = 0; i < counts.size(); ++i) {
                const double more = counts[i] > before->second[i] ? static_cast<double>(counts[i] - before->second[i]) : 0.0;
                sum += more;
                if (more > most) {
                    most = more;
                    busiest = i;
                }
            }
            all += sum;
            if (sum > 0)
                sources.push_back({std::string(key), sourceName(key, line), threads[busiest], sum / elapsed});
        }
        now.insert_or_assign(std::string(key), std::move(counts));
    }
    before_ = std::move(now);
    beforeTime_ = nowSeconds;

    std::ranges::stable_sort(sources, std::greater{}, &Source::rate);
    sources.resize(std::min(sources.size(), kMostSources));
    std::vector<Device> out;
    out.reserve(sources.size());
    for (Source& source : sources)
        out.push_back({"interrupt:" + source.id, "kernel-interrupt", "kernel", std::move(source.name),
                       {
                           Reading::number(MetricId::InterruptRate, source.rate),
                           Reading::maybe(MetricId::InterruptShare, percentOf(source.rate * elapsed, all)),
                           Reading::text(MetricId::InterruptThread, "Thread " + source.thread),
                       }});
    return out;
}

}  // namespace argussweep
