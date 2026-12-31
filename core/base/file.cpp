#include "core/base/file.h"

#include "core/base/parse.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>

namespace argussweep {
namespace {

constexpr std::size_t kFirstChunk = 4096;

struct DirCloser {
    void operator()(DIR* dir) const noexcept { ::closedir(dir); }
};

}  // namespace

int readInto(int dir, const char* path, std::string& buffer, std::size_t limit)
{
    buffer.clear();
    // O_NONBLOCK: a pipe or a sleeping device behind the name must never stop the program.
    const UniqueFd file(::openat(dir, path, O_RDONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK));
    if (!file)
        return errno;
    std::size_t used = 0;
    while (used < limit) {
        // Kernel files report size 0, so grow until read() returns nothing.
        const std::size_t want = std::min(limit, std::max(buffer.capacity(), used + kFirstChunk));
        buffer.resize(want);
        const ssize_t got = ::read(file.get(), buffer.data() + used, want - used);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            const int error = errno;
            buffer.clear();
            return error;
        }
        if (got == 0)
            break;
        used += static_cast<std::size_t>(got);
    }
    buffer.resize(used);
    return 0;
}

ReadResult readFile(int dir, const char* path, std::size_t limit)
{
    std::string text;
    if (const int error = readInto(dir, path, text, limit); error != 0)
        return std::unexpected(error);
    return text;
}

ReadResult readFile(const std::string& path, std::size_t limit) { return readFile(AT_FDCWD, path.c_str(), limit); }

std::string readLine(const std::string& path)
{
    const ReadResult text = readFile(path);
    return text ? std::string(trim(firstLine(*text))) : std::string();
}

std::optional<std::uint64_t> readUnsigned(const std::string& path) { return parseNumber<std::uint64_t>(readLine(path)); }
std::optional<std::int64_t> readSigned(const std::string& path) { return parseNumber<std::int64_t>(readLine(path)); }

std::optional<std::string> readLink(int dir, const char* path)
{
    std::string target(PATH_MAX, '\0');
    const ssize_t length = ::readlinkat(dir, path, target.data(), target.size());
    if (length < 0)
        return std::nullopt;
    target.resize(static_cast<std::size_t>(length));
    return target;
}

std::string linkName(const std::string& path)
{
    const auto target = readLink(AT_FDCWD, path.c_str());
    return target ? target->substr(target->rfind('/') + 1) : std::string();
}

int forEachEntry(int dir, const char* path, const std::function<bool(const char*)>& visit)
{
    UniqueFd fd(::openat(dir, path, O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!fd)
        return errno;
    // fdopendir takes the descriptor over only when it succeeds, so hand it a copy and let both owners close their own.
    const int copy = ::fcntl(fd.get(), F_DUPFD_CLOEXEC, 0);
    if (copy < 0)
        return errno;
    const std::unique_ptr<DIR, DirCloser> stream(::fdopendir(copy));
    if (!stream) {
        const int error = errno;
        ::close(copy);
        return error;
    }
    errno = 0;
    while (const dirent* entry = ::readdir(stream.get())) {
        const std::string_view name(entry->d_name);
        if (name != "." && name != ".." && !visit(entry->d_name))
            return 0;
        errno = 0;
    }
    return errno;
}

std::vector<std::string> listFolder(const std::string& path)
{
    std::vector<std::string> names;
    (void)forEachEntry(AT_FDCWD, path.c_str(), [&](const char* name) {
        names.emplace_back(name);
        return names.size() < kMaxProcesses;
    });
    std::ranges::sort(names);
    return names;
}

bool exists(const std::string& path) { return ::faccessat(AT_FDCWD, path.c_str(), F_OK, 0) == 0; }

}  // namespace argussweep
