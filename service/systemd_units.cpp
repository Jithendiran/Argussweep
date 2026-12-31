#include "service/systemd_units.h"

#include "bus/log.h"
#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/process/app_id.h"

#include <algorithm>

namespace argussweep {
namespace {

constexpr double kRefreshSeconds = 3.0;
constexpr char kName[] = "org.freedesktop.systemd1", kPath[] = "/org/freedesktop/systemd1", kInterface[] = "org.freedesktop.systemd1.Manager";

// `frozen`: Linux holds all processes of the service.
std::string stateText(std::string_view active, std::string_view detail, bool frozen)
{
    if (frozen)
        return "Paused";
    // It ended by itself, and systemd waits a moment before it starts it again.
    if (detail == "auto-restart")
        return "Restarting";
    // Services that do one job and end stay "active" for systemd, but nothing of them runs.
    if (active == "active" && detail == "exited")
        return "Finished";
    struct State {
        std::string_view id, text;
    };
    constexpr State kStates[] = {{"active", "Running"},      {"inactive", "Stopped"},      {"failed", "Failed"},
                                 {"activating", "Starting"}, {"deactivating", "Stopping"}, {"reloading", "Reloading"}};
    for (const State& state : kStates)
        if (state.id == active)
            return std::string(state.text);
    return cleanText(active, 32);
}

// Whether systemd starts a service by itself, in words, from the state of its file.
std::string startupText(std::string_view state)
{
    struct Word {
        std::string_view id, text;
    };
    constexpr Word kWords[] = {{"enabled", "Yes"},          {"enabled-runtime", "Until the next start"},      {"disabled", "No"},
                               {"masked", "Blocked"},       {"static", "When another service needs it"},      {"indirect", "When another service needs it"},
                               {"generated", "Yes, made from another file"}, {"alias", "As another service"}};
    for (const Word& word : kWords)
        if (word.id == state)
            return std::string(word.text);
    return cleanText(state, 32);
}

// "user@1000.service" is made from the file "user@.service".
std::string unitFile(std::string_view unit)
{
    const std::size_t at = unit.find('@'), dot = unit.rfind('.');
    return at == std::string_view::npos || dot == std::string_view::npos || dot < at ? std::string(unit) : std::string(unit.substr(0, at + 1)) + std::string(unit.substr(dot));
}

// The reading "starts by itself" of one service. Waiting until the list of unit files has arrived.
Reading startupOf(const std::map<std::string, std::string, std::less<>>& files, std::string_view unit)
{
    const auto file = files.find(unitFile(unit));
    if (file == files.end())
        return Reading::missing(MetricId::ServiceStartup, files.empty() ? Status::Waiting : Status::Unsupported);
    return Reading::text(MetricId::ServiceStartup, startupText(file->second));
}

// "frozen 1" in the group's list of events.
bool isFrozen(const std::string& folder)
{
    const ReadResult events = readFile(folder + "/cgroup.events");
    std::string_view rest = events ? std::string_view(*events) : std::string_view();
    while (!rest.empty()) {
        std::string_view line = nextLine(rest);
        if (nextWord(line) == "frozen")
            return nextWord(line) == "1";
    }
    return false;
}

// The control groups a service can be in: the given folders and the slices inside them. Services made from one file get
// a slice of their own (system-getty.slice), and "user@1000.service" is in user.slice/user-1000.slice.
std::vector<std::string> groupFolders(const std::vector<std::string>& bases)
{
    std::vector<std::string> folders = bases;
    for (const std::string& base : bases)
        for (const std::string& name : listFolder(base))
            if (name.ends_with(".slice"))
                folders.push_back(base + name + "/");
    return folders;
}

}  // namespace

SystemdUnits::SystemdUnits(sd_event* event, sd_bus* userBus, const SystemPaths& paths)
    : event_(event), managers_{Manager{.scope = "system", .bus = nullptr, .folders = {paths.sys + "/fs/cgroup/system.slice/", paths.sys + "/fs/cgroup/user.slice/"}},
                               Manager{.scope = "user", .bus = userBus, .folders = {}}}
{
    // .../user.slice/user-1000.slice/user@1000.service/app.slice/<this service>
    const ReadResult own = readFile(paths.proc + "/self/cgroup");
    const std::string_view path = own ? cgroupPath(*own) : std::string_view{};
    const std::size_t manager = path.find("/user@");
    if (const std::size_t end = manager == std::string_view::npos ? manager : path.find('/', manager + 1); end != std::string_view::npos)
        for (const char* slice : {"app.slice", "session.slice", "background.slice"})
            managers_[1].folders.push_back(paths.sys + "/fs/cgroup" + std::string(path.substr(0, end)) + "/" + slice + "/");
}

std::vector<Device> SystemdUnits::collect(double nowSeconds)
{
    if (!systemBus_) {
        sd_bus* raw = nullptr;
        if (const int result = sd_bus_open_system(&raw); result < 0) {
            log::debug("no system bus: {}", result);
        } else {
            systemBus_.reset(raw);
            if (sd_bus_attach_event(raw, event_, SD_EVENT_PRIORITY_IDLE) < 0)
                systemBus_.reset();
        }
        managers_[0].bus = systemBus_.get();
    }
    if (nowSeconds - lastRequest_ >= kRefreshSeconds) {
        lastRequest_ = nowSeconds;
        for (Manager& manager : managers_)
            request(manager);
    }
    std::vector<Device> all;
    const bool waiting = std::ranges::any_of(managers_, [](const Manager& manager) { return manager.status == Status::Waiting; });
    const bool available = std::ranges::any_of(managers_, [](const Manager& manager) { return manager.status == Status::Ok; });
    const auto status = waiting ? Status::Waiting : available ? Status::Ok : Status::Failed;
    all.push_back({"service:status", "service-status", "", "",
                   {status == Status::Ok ? Reading::text(MetricId::ServiceState, "") : Reading::missing(MetricId::ServiceState, status)}});
    for (const Manager& manager : managers_)
        all.insert(all.end(), manager.services.begin(), manager.services.end());
    return all;
}

void SystemdUnits::rest() noexcept
{
    lastRequest_ = 0;
    for (Manager& manager : managers_) {
        manager.pending.reset();  // cancels an answer that is still on its way
        manager.pendingFiles.reset();
        manager.services.clear();
        manager.startup.clear();
        manager.status = Status::Waiting;
    }
    managers_[0].bus = nullptr;
    systemBus_.reset();
}

void SystemdUnits::request(Manager& manager)
{
    if (manager.pending)
        return;
    if (manager.bus == nullptr) {
        manager.status = Status::Failed;
        return;
    }
    sd_bus_slot* slot = nullptr;
    const int result = sd_bus_call_method_async(manager.bus, &slot, kName, kPath, kInterface, "ListUnitsByPatterns", &SystemdUnits::received,
                                                &manager, "asas", 0, 1, "*.service");
    if (result < 0) {
        log::debug("asking the {} services failed: {}", manager.scope, result);
        if (manager.status == Status::Waiting)
            manager.status = Status::Failed;
        return;
    }
    manager.pending.reset(slot);
    // Once while someone looks: these files change only when software is installed or a person changes them.
    if (manager.startup.empty() && !manager.pendingFiles) {
        slot = nullptr;
        if (sd_bus_call_method_async(manager.bus, &slot, kName, kPath, kInterface, "ListUnitFilesByPatterns", &SystemdUnits::receivedFiles,
                                     &manager, "asas", 0, 1, "*.service") >= 0)
            manager.pendingFiles.reset(slot);
    }
}

int SystemdUnits::receivedFiles(sd_bus_message* reply, void* data, sd_bus_error*)
{
    auto& manager = *static_cast<Manager*>(data);
    manager.pendingFiles.reset();
    if (sd_bus_message_is_method_error(reply, nullptr) > 0 || sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "(ss)") < 0)
        return 0;  // the services are shown without it
    const char *path = nullptr, *state = nullptr;
    while (sd_bus_message_read(reply, "(ss)", &path, &state) > 0) {
        const std::string_view file(path);
        manager.startup.insert_or_assign(std::string(file.substr(file.rfind('/') + 1)), state);
    }
    // The services can have arrived first: without this they would say "waiting" until they are listed again.
    const std::size_t prefix = (std::string("service:") + manager.scope + ":").size();
    for (Device& service : manager.services)
        for (Reading& reading : service.readings)
            if (reading.metric == MetricId::ServiceStartup)
                reading = startupOf(manager.startup, std::string_view(service.id).substr(prefix));
    return 0;
}

int SystemdUnits::received(sd_bus_message* reply, void* data, sd_bus_error*)
{
    auto& manager = *static_cast<Manager*>(data);
    manager.pending.reset();
    if (sd_bus_message_is_method_error(reply, nullptr) > 0) {
        log::debug("the {} services were not listed: {}", manager.scope, sd_bus_message_get_error(reply)->message);
        if (manager.status == Status::Waiting)
            manager.status = Status::Failed;
        return 0;
    }
    if (sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "(ssssssouso)") < 0) {
        if (manager.status == Status::Waiting)
            manager.status = Status::Failed;
        return 0;
    }
    std::vector<Device> services;
    const std::vector<std::string> folders = groupFolders(manager.folders);
    const char *name, *description, *load, *active, *detail, *following, *path, *jobKind, *jobPath;
    std::uint32_t job = 0;
    while (sd_bus_message_read(reply, "(ssssssouso)", &name, &description, &load, &active, &detail, &following, &path, &job, &jobKind,
                               &jobPath) > 0) {
        if (std::string_view(load) == "not-found")
            continue;  // only mentioned by another service, not installed
        std::optional<std::uint64_t> memory;
        bool frozen = false;
        for (const std::string& folder : folders)
            if ((memory = readUnsigned(folder + name + "/memory.current"))) {
                frozen = isFrozen(folder + name);
                break;
            }
        services.push_back({std::string("service:") + manager.scope + ":" + name, "service", manager.scope, cleanText(unescape(name), 256),
                            {
                                Reading::text(MetricId::ServiceState, stateText(active, detail, frozen)),
                                Reading::text(MetricId::ServiceDetail, detail),
                                Reading::text(MetricId::ServiceDescription, cleanText(description, 256)),
                                Reading::maybe(MetricId::ServiceMemory, memory),
                                startupOf(manager.startup, name),
                            }});
    }
    manager.services = std::move(services);
    manager.status = Status::Ok;
    return 0;
}

}  // namespace argussweep
