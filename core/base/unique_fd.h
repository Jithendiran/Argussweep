// Owns one file descriptor and closes it exactly once.
#pragma once
#include <unistd.h>
#include <utility>

namespace argussweep {

class UniqueFd {
public:
    UniqueFd() noexcept = default;
    explicit UniqueFd(int fd) noexcept : fd_(fd) {}
    ~UniqueFd() { reset(); }
    UniqueFd(UniqueFd&& other) noexcept : fd_(std::exchange(other.fd_, kNone)) {}
    UniqueFd& operator=(UniqueFd&& other) noexcept
    {
        if (this != &other) {
            reset();
            fd_ = std::exchange(other.fd_, kNone);
        }
        return *this;
    }
    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;

    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] explicit operator bool() const noexcept { return fd_ >= 0; }

private:
    static constexpr int kNone = -1;
    // Closes the file now.
    void reset() noexcept
    {
        if (fd_ >= 0)
            ::close(fd_);
        fd_ = kNone;
    }
    int fd_ = kNone;
};

}  // namespace argussweep
