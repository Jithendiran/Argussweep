#include "service/media_streams.h"

#include "bus/log.h"
#include "core/base/parse.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <pipewire/pipewire.h>

namespace argussweep {
namespace {

struct MediaClass {
    std::string_view pipewire;
    const char* kind;
    bool stream = false;  // a program playing or recording, not a device
};
constexpr std::array kClasses{
    MediaClass{"Audio/Sink", "audio-output"},          MediaClass{"Audio/Source", "audio-input"},
    MediaClass{"Audio/Duplex", "audio-output"},        MediaClass{"Video/Source", "camera"},
    MediaClass{"Stream/Output/Audio", "audio-playing", true}, MediaClass{"Stream/Input/Audio", "audio-recording", true},
    MediaClass{"Stream/Input/Video", "camera-user", true},
};

constexpr char kUnknownState[] = "Unknown";

// What we show for a media class of PipeWire; nullptr when it is none we show.
const MediaClass* classOf(std::string_view mediaClass)
{
    for (const MediaClass& item : kClasses)
        if (item.pipewire == mediaClass)
            return &item;
    return nullptr;
}

// What a node is doing, for people.
const char* stateText(pw_node_state state)
{
    switch (state) {
    case PW_NODE_STATE_RUNNING: return "In use";
    case PW_NODE_STATE_IDLE: return "Ready";
    case PW_NODE_STATE_SUSPENDED: return "Not in use";
    case PW_NODE_STATE_CREATING: return "Starting";
    case PW_NODE_STATE_ERROR: return "Error";
    }
    return kUnknownState;
}

// One property of a PipeWire object, safe to show; empty when it is missing.
std::string property(const spa_dict* properties, const char* key)
{
    const char* const value = properties != nullptr ? spa_dict_lookup(properties, key) : nullptr;
    return value != nullptr ? cleanText(value, 256) : std::string();
}

template <auto Destroy>
struct Deleter {
    void operator()(auto* object) const noexcept { Destroy(object); }
};

}  // namespace

// One connection to PipeWire. Everything runs inside collect(): no thread, no callback at another time.
class MediaStreams::Connection {
public:
    [[nodiscard]] static std::unique_ptr<Connection> open();
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    void update();  // takes in what changed since the last call, without waiting
    void settle();  // after connecting: waits a moment for the first answers, so that the first reading is complete
    [[nodiscard]] bool broken() const noexcept { return broken_; }
    [[nodiscard]] std::vector<Device> devices() const;

private:
    int iterate(int timeoutMs)
    {
        pw_loop_enter(loop_.get());
        const int handled = pw_loop_iterate(loop_.get(), timeoutMs);
        pw_loop_leave(loop_.get());
        return handled;
    }
    struct Node {
        Connection* owner = nullptr;
        pw_proxy* proxy = nullptr;
        spa_hook hook{};
        std::string kind, name, state = kUnknownState;
        bool stream = false;
        std::optional<std::uint32_t> pid, client;
        Node() = default;
        Node(const Node&) = delete;
        Node& operator=(const Node&) = delete;
        ~Node()
        {
            if (proxy != nullptr) {
                spa_hook_remove(&hook);
                pw_proxy_destroy(proxy);
            }
        }
    };
    struct Link {
        std::uint32_t from = 0, to = 0;
    };
    Connection() = default;

    static void onGlobal(void* self, std::uint32_t id, std::uint32_t permissions, const char* type, std::uint32_t version, const spa_dict* properties);
    static void onGlobalRemoved(void* self, std::uint32_t id);
    static void onNodeInfo(void* node, const pw_node_info* info);
    static void onError(void* self, std::uint32_t id, int sequence, int result, const char* message);

    std::unique_ptr<pw_loop, Deleter<pw_loop_destroy>> loop_;
    std::unique_ptr<pw_context, Deleter<pw_context_destroy>> context_;
    pw_core* core_ = nullptr;
    pw_registry* registry_ = nullptr;
    spa_hook coreHook_{}, registryHook_{};
    std::map<std::uint32_t, std::unique_ptr<Node>> nodes_;  // the address of a Node must not change: PipeWire keeps it
    std::map<std::uint32_t, Link> links_;
    std::map<std::uint32_t, std::uint32_t> clients_;  // connection to PipeWire: the process at its other end
    bool broken_ = false;
};

std::unique_ptr<MediaStreams::Connection> MediaStreams::Connection::open()
{
    static const pw_core_events kCoreEvents = [] {
        pw_core_events events{};
        events.version = PW_VERSION_CORE_EVENTS;
        events.error = &Connection::onError;
        return events;
    }();
    static const pw_registry_events kRegistryEvents = [] {
        pw_registry_events events{};
        events.version = PW_VERSION_REGISTRY_EVENTS;
        events.global = &Connection::onGlobal;
        events.global_remove = &Connection::onGlobalRemoved;
        return events;
    }();

    std::unique_ptr<Connection> self(new Connection);
    self->loop_.reset(pw_loop_new(nullptr));
    if (!self->loop_)
        return nullptr;
    // Without the real-time module: it leaked memory each time the connection was opened, and this program plays no sound.
    // The context takes these properties over and frees them itself.
    self->context_.reset(pw_context_new(self->loop_.get(), pw_properties_new("module.rt", "false", nullptr), 0));
    if (!self->context_)
        return nullptr;
    self->core_ = pw_context_connect(self->context_.get(), nullptr, 0);
    if (self->core_ == nullptr) {
        log::debug("PipeWire is not running");
        return nullptr;
    }
    pw_core_add_listener(self->core_, &self->coreHook_, &kCoreEvents, self.get());
    self->registry_ = pw_core_get_registry(self->core_, PW_VERSION_REGISTRY, 0);
    if (self->registry_ == nullptr)
        return nullptr;
    pw_registry_add_listener(self->registry_, &self->registryHook_, &kRegistryEvents, self.get());
    return self;
}

MediaStreams::Connection::~Connection()
{
    nodes_.clear();  // before the connection they belong to
    if (registry_ != nullptr) {
        spa_hook_remove(&registryHook_);
        pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry_));
    }
    if (core_ != nullptr) {
        spa_hook_remove(&coreHook_);
        pw_core_disconnect(core_);
    }
}

void MediaStreams::Connection::update()
{
    constexpr int kMostRounds = 100;
    for (int i = 0; i < kMostRounds && !broken_ && iterate(0) > 0; ++i) {
    }
}

void MediaStreams::Connection::settle()
{
    constexpr int kRounds = 10, kRoundMs = 5;  // never longer than 50 ms
    const auto known = [](const auto& item) { return item.second->state != kUnknownState; };
    for (int i = 0; i < kRounds && !broken_ && (nodes_.empty() || !std::ranges::all_of(nodes_, known)); ++i)
        iterate(kRoundMs);
}

void MediaStreams::Connection::onGlobal(void* data, std::uint32_t id, std::uint32_t, const char* type, std::uint32_t, const spa_dict* properties)
{
    static const pw_node_events kNodeEvents = [] {
        pw_node_events events{};
        events.version = PW_VERSION_NODE_EVENTS;
        events.info = &Connection::onNodeInfo;
        return events;
    }();
    auto& self = *static_cast<Connection*>(data);
    const std::string_view kind(type);
    if (kind == PW_TYPE_INTERFACE_Link) {
        const auto end = [&](const char* key) { return parseNumber<std::uint32_t>(property(properties, key)).value_or(0); };
        self.links_[id] = {end(PW_KEY_LINK_OUTPUT_NODE), end(PW_KEY_LINK_INPUT_NODE)};
        return;
    }
    if (kind == PW_TYPE_INTERFACE_Client) {
        if (const auto pid = parseNumber<std::uint32_t>(property(properties, PW_KEY_SEC_PID)))
            self.clients_[id] = *pid;
        return;
    }
    if (kind != PW_TYPE_INTERFACE_Node)
        return;
    const MediaClass* const known = classOf(property(properties, PW_KEY_MEDIA_CLASS));
    if (known == nullptr)
        return;
    auto node = std::make_unique<Node>();
    node->owner = &self;
    node->kind = known->kind;
    node->stream = known->stream;
    node->client = parseNumber<std::uint32_t>(property(properties, PW_KEY_CLIENT_ID));
    node->name = property(properties, PW_KEY_NODE_DESCRIPTION);
    if (node->name.empty())
        node->name = property(properties, PW_KEY_NODE_NAME);
    node->proxy = static_cast<pw_proxy*>(pw_registry_bind(self.registry_, id, type, PW_VERSION_NODE, 0));
    if (node->proxy != nullptr)
        pw_node_add_listener(reinterpret_cast<pw_node*>(node->proxy), &node->hook, &kNodeEvents, node.get());
    self.nodes_[id] = std::move(node);
}

void MediaStreams::Connection::onGlobalRemoved(void* data, std::uint32_t id)
{
    auto& self = *static_cast<Connection*>(data);
    self.nodes_.erase(id);
    self.links_.erase(id);
    self.clients_.erase(id);
}

void MediaStreams::Connection::onNodeInfo(void* data, const pw_node_info* info)
{
    auto& node = *static_cast<Node*>(data);
    if (info->change_mask & PW_NODE_CHANGE_MASK_STATE)
        node.state = stateText(info->state);
    if (info->change_mask & PW_NODE_CHANGE_MASK_PROPS) {
        node.pid = parseNumber<std::uint32_t>(property(info->props, PW_KEY_APP_PROCESS_ID));
        if (std::string app = property(info->props, PW_KEY_APP_NAME); !app.empty())
            node.name = std::move(app);
    }
}

void MediaStreams::Connection::onError(void* data, std::uint32_t id, int, int result, const char* message)
{
    log::debug("PipeWire: {} ({})", message, result);
    if (id == PW_ID_CORE)
        static_cast<Connection*>(data)->broken_ = true;  // the server went away; collect() connects again
}

std::vector<Device> MediaStreams::Connection::devices() const
{
    std::vector<Device> out;
    for (const auto& [id, node] : nodes_) {
        Device device{"media:" + std::to_string(id), node->kind, "", node->name, {Reading::text(MetricId::MediaState, node->state)}};
        // A program that came through PulseAudio says its process itself. One that talks to PipeWire directly does not:
        // there PipeWire knows the process at the other end of its connection.
        std::optional<std::uint32_t> pid = node->pid;
        if (!pid && node->stream && node->client)
            if (const auto client = clients_.find(*node->client); client != clients_.end())
                pid = client->second;
        if (pid)
            device.readings.push_back(Reading::number(MetricId::MediaProgram, *pid));
        for (const auto& [linkId, link] : links_) {
            const std::uint32_t other = link.from == id ? link.to : link.to == id ? link.from : 0;
            if (const auto target = nodes_.find(other); device.parent.empty() && target != nodes_.end() && !target->second->stream) {
                device.parent = "media:" + std::to_string(other);
                device.readings.push_back(Reading::text(MetricId::MediaTarget, target->second->name));
            }
        }
        out.push_back(std::move(device));
    }
    return out;
}

MediaStreams::MediaStreams() { pw_init(nullptr, nullptr); }
MediaStreams::~MediaStreams()
{
    connection_.reset();
    pw_deinit();
}

std::vector<Device> MediaStreams::collect(double)
{
    if (connection_ && connection_->broken())
        connection_.reset();
    if (!connection_) {
        connection_ = Connection::open();
        if (!connection_)
            return {};
        connection_->settle();
    }
    connection_->update();
    return connection_->devices();
}

void MediaStreams::rest() noexcept { connection_.reset(); }

}  // namespace argussweep
