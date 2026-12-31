// Turns a counter that only grows (bytes, ticks) into "per second".
#pragma once
#include "core/constants.h"

#include <cstdint>
#include <optional>

namespace argussweep {

class CounterRate {
public:
    // Nothing on the first reading, after a long gap, or when the counter went back (device replaced, driver reloaded).
    [[nodiscard]] std::optional<double> update(std::uint64_t counter, double nowSeconds) noexcept
    {
        std::optional<double> rate;
        const double elapsed = nowSeconds - time_;
        if (valid_ && elapsed > 0 && elapsed <= kMaxRateGapSeconds && counter >= counter_)
            rate = static_cast<double>(counter - counter_) / elapsed;
        counter_ = counter;
        time_ = nowSeconds;
        valid_ = true;
        return rate;
    }
    void reset() noexcept { valid_ = false; }

private:
    std::uint64_t counter_ = 0;
    double time_ = 0;
    bool valid_ = false;
};

}  // namespace argussweep
