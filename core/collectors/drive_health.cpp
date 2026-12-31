// Turns what a drive reports about itself into readings. Who asks the drive is not decided here.
#include "core/collectors/collectors.h"

#include <algorithm>

namespace argussweep {
namespace {

enum Level { Good = 0, Watch = 1, BackUp = 2 };
struct Verdict {
    Level level;
    std::string reason;
};

constexpr double kLittleLife = 10.0, kLessLife = 20.0;  // percent left

// A number with the right word: "1 sector", "2 sectors".
std::string counted(std::uint64_t count, const char* one, const char* many)
{
    return std::to_string(count) + " " + (count == 1 ? one : many);
}

// The first that applies, the worst first.
Verdict judge(const DriveSmart& smart)
{
    std::string warnings;
    bool serious = false;
    for (const std::string& warning : smart.warnings) {
        warnings += (warnings.empty() ? "" : ", ") + warning;
        serious = serious || warning != "temperature";
    }
    if (smart.failing)
        return {BackUp, "the drive says it is failing"};
    if (serious)
        return {BackUp, "the drive warns: " + warnings};
    if (smart.lifeLeft && *smart.lifeLeft < kLittleLife)
        return {BackUp, "little of its life is left"};
    if (const auto count = smart.uncorrectable.value_or(0); count > 0)
        return {Watch, counted(count, "read", "reads") + " could not be corrected"};
    if (const auto count = std::max(smart.pending.value_or(0), smart.unreadable.value_or(0)); count > 0)
        return {Watch, counted(count, "sector", "sectors") + " cannot be read"};
    if (const auto count = smart.reallocated.value_or(0); count > 0)
        return {Watch, counted(count, "bad sector was", "bad sectors were") + " replaced"};
    if (const auto count = smart.mediaErrors.value_or(0); count > 0)
        return {Watch, counted(count, "data error", "data errors")};
    if (!warnings.empty())
        return {Watch, "the drive is too hot"};
    if (smart.lifeLeft && *smart.lifeLeft <= kLessLife)
        return {Watch, std::to_string(static_cast<int>(*smart.lifeLeft)) + " % of its life is left"};
    if (smart.attributesFailing.value_or(0) > 0)
        return {Watch, "a value is past its limit"};
    if (smart.badSectors.value_or(0) > 0)
        return {Watch, "it has bad sectors"};
    return {Good, ""};
}

// The verdict as a sentence for people.
std::string words(const Verdict& verdict)
{
    if (verdict.level == Good)
        return "Good";
    return verdict.level == Watch ? "Watch: " + verdict.reason + ". Keep a backup." : "Back up now: " + verdict.reason;
}

// The reading that has the unit of this value.
MetricId metricOf(DriveValue::Unit unit)
{
    switch (unit) {
    case DriveValue::Unit::Seconds: return MetricId::DiskRawTime;
    case DriveValue::Unit::Celsius: return MetricId::DiskRawTemperature;
    case DriveValue::Unit::Bytes: return MetricId::DiskRawBytes;
    case DriveValue::Unit::Count: break;
    }
    return MetricId::DiskRawCount;
}

}  // namespace

void countAtaValues(const std::string& model, DriveSmart& smart)
{
    // Attribute 202 means other things on other makes; Crucial and Micron document it as the life left.
    const bool crucial = model.starts_with("CT") || model.starts_with("Micron");
    for (const DriveValue& value : smart.values) {
        const auto count = static_cast<std::uint64_t>(std::max(value.number, 0.0));
        switch (value.id) {
        case 5: smart.reallocated = count; break;
        case 12: smart.powerCycles = count; break;
        case 187: smart.uncorrectable = count; break;
        case 197: smart.pending = count; break;
        case 198: smart.unreadable = count; break;
        case 199: smart.cableErrors = count; break;
        case 202:
            if (crucial && value.score && *value.score >= 0 && *value.score <= 100)
                smart.lifeLeft = *value.score;
            break;
        default: break;
        }
    }
}

Device driveHealth(const std::string& disk, const DriveSmart& smart)
{
    Device out{"health:" + disk, "drive-health", "disk:" + disk, "Drive health", {}};
    const auto addFirmware = [&] {
        if (!smart.firmware.empty())
            out.readings.push_back(Reading::text(MetricId::DiskFirmware, smart.firmware));
    };
    if (!smart.read) {
        out.readings.push_back(Reading::missing(MetricId::DiskHealth, Status::Waiting));
        addFirmware();
        return out;
    }
    const Verdict verdict = judge(smart);
    out.readings.push_back(Reading::text(MetricId::DiskHealth, words(verdict)));
    out.readings.push_back(Reading::number(MetricId::DiskHealthLevel, verdict.level));
    const auto add = [&](MetricId metric, const auto& value) {
        if (value)
            out.readings.push_back(Reading::number(metric, static_cast<double>(*value)));
    };
    add(MetricId::DiskTemperature, smart.celsius);
    add(MetricId::DiskPowerOn, smart.powerOnSeconds);
    add(MetricId::DiskPowerCycles, smart.powerCycles);
    add(MetricId::DiskUncorrectable, smart.uncorrectable);
    add(MetricId::DiskReallocated, smart.reallocated);
    add(MetricId::DiskPending, smart.pending);
    add(MetricId::DiskUnreadable, smart.unreadable);
    add(MetricId::DiskCableErrors, smart.cableErrors);
    add(MetricId::DiskLifeLeft, smart.lifeLeft);
    add(MetricId::DiskSpare, smart.spare);
    add(MetricId::DiskMediaErrors, smart.mediaErrors);
    add(MetricId::DiskUnsafeShutdowns, smart.unsafeShutdowns);
    add(MetricId::DiskLifeWritten, smart.writtenBytes);
    add(MetricId::DiskLifeRead, smart.readBytes);
    if (!smart.selfTest.empty())
        out.readings.push_back(Reading::text(MetricId::DiskSelfTest, smart.selfTest == "success" ? "Passed" : smart.selfTest));
    addFirmware();
    return out;
}

std::vector<Device> driveValues(const std::string& disk, const DriveSmart& smart)
{
    std::vector<Device> out;
    if (!smart.read)
        return out;
    for (const DriveValue& value : smart.values) {
        std::string key = value.id != 0 ? std::to_string(value.id) : value.name;
        std::ranges::replace(key, ' ', '-');
        Device line{"health:" + disk + ":" + key, "drive-value", "health:" + disk, value.name,
                    {Reading::number(metricOf(value.unit), value.number)}};
        if (value.score)
            line.readings.push_back(Reading::number(MetricId::DiskRawScore, *value.score));
        if (value.limit)
            line.readings.push_back(Reading::number(MetricId::DiskRawLimit, *value.limit));
        out.push_back(std::move(line));
    }
    return out;
}

}  // namespace argussweep
