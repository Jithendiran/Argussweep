// Speakers, microphones and cameras, and the apps using them, from the PipeWire sound and video server.
#pragma once
#include "core/collector.h"

#include <memory>

namespace argussweep {

class MediaStreams final : public Collector {
public:
    MediaStreams();
    ~MediaStreams() override;
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Media; }
    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override;
    void rest() noexcept override;

private:
    class Connection;  // PipeWire's C types stay out of this header
    std::unique_ptr<Connection> connection_;
};

}  // namespace argussweep
