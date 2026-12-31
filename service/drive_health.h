// What the drives say about their own health. UDisks2 asks them and tells every user; this program only listens.
// It asks as soon as it starts and keeps the last answers while nobody looks: health changes slowly, and the
// card must be there when the page opens, not a moment later.
#pragma once
#include "bus/bus.h"
#include "core/collectors/collectors.h"

#include <map>
#include <string>

namespace argussweep {

class DriveHealth final : public Collector {
public:
    explicit DriveHealth(sd_event* event);
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Health; }
    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override;
    void rest() noexcept override;

private:
    struct Drive {
        DriveHealth* owner = nullptr;
        std::string object;  // of UDisks2
        std::string model;
        DriveSmart smart;
        bool updated = false;  // UDisks2 has asked the drive
        SlotPtr details;       // the second question: the drive's table of values
    };
    // Asks UDisks2 for its drives. The answer goes to listed().
    void ask();
    // The drives with their summaries. Asks each of them for its table of values.
    static int listed(sd_bus_message* reply, void* data, sd_bus_error* error);
    // The table of values of a SATA drive.
    static int ataDetails(sd_bus_message* reply, void* data, sd_bus_error* error);
    // The table of values of an NVMe drive.
    static int nvmeDetails(sd_bus_message* reply, void* data, sd_bus_error* error);

    sd_event* event_;
    BusPtr bus_;
    SlotPtr pending_;
    std::map<std::string, Drive> drives_;  // by the kernel's name ("sda"); a Drive must not move while asked
    double nextRequest_ = 0;
};

}  // namespace argussweep
