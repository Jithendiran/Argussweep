#include "device_models.h"

#include <KLocalizedString>
#include <algorithm>
#include <tuple>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

constexpr QStringView kFirst = u"first:", kNamed = u"named:";
constexpr QStringView kTypeMetric = u"device.type";  // chooses the icon; not a reading to show
constexpr QStringView kMakerMetric = u"device.maker";
const QString kInternal = u"internal"_s;  // the section of readings that are for the app, not for people

// The value with its unit, or in words why there is none.
QString shownText(const client::Reading &reading, const client::MetricInfo &info)
{
    return client::formatReading(reading, info, Session::instance().settings()->units());
}

// What the catalogue says about a reading.
client::MetricInfo infoOf(const QString &metric)
{
    // A service of another version may send readings this list does not have: then the id is its name.
    return Session::instance().catalogue().value(metric, {.id = metric, .label = metric, .unit = {}, .access = {}, .section = {}, .source = {}, .help = {}});
}

// Private values are never part of a list, a search or a summary: only a click on the reading itself shows them.
bool isPublic(const client::Reading &reading, const client::MetricInfo &info)
{
    return reading.status == client::ReadingStatus::Ok && info.access != u"private" && info.section != kInternal;
}

const client::Reading *find(const QList<client::Reading> &readings, QStringView metric)
{
    const auto found = std::ranges::find(readings, metric, &client::Reading::id);
    return found == readings.cend() ? nullptr : &*found;
}

// The readings after the first in one line, for lists.
QString summary(const DeviceRow &row)
{
    QStringList parts;
    for (const client::Reading &reading : row.readings.mid(1)) {
        const client::MetricInfo info = infoOf(reading.id);
        if (!isPublic(reading, info))
            continue;
        const QString value = shownText(reading, info);
        // Who made it needs no heading, and is left out when the name says it already.
        if (reading.id == kMakerMetric) {
            if (!row.name.contains(value, Qt::CaseInsensitive) && !value.contains(row.name, Qt::CaseInsensitive))
                parts.append(value);
        } else {
            parts.append(i18nc("name of a reading: its value", "%1: %2", info.label, value));
        }
    }
    return parts.join(u" · ");
}

// Every reading of a row by its id, for the columns of a table.
QVariantMap cells(const DeviceRow &row)
{
    QVariantMap out;
    for (const client::Reading &reading : row.readings)
        if (const client::MetricInfo info = infoOf(reading.id); isPublic(reading, info))
            out.insert(reading.id, QVariantMap{{u"text"_s, shownText(reading, info)}, {u"number"_s, reading.value}});
    return out;
}

// The code for what a device is ("ssd", "headset"), which chooses its icon. Empty: not known.
QString typeOf(const QList<client::Reading> &readings)
{
    const client::Reading *const type = find(readings, kTypeMetric);
    return type == nullptr ? QString() : type->value.toString();
}

}  // namespace

// ---- DeviceListModel

DeviceListModel::DeviceListModel(QObject *parent) : SyncedListModel(parent)
{
    connect(&Session::instance(), &Session::devicesChanged, this, [this] { update(); });
    connect(Session::instance().settings(), &Settings::changed, this, [this] { update(true); });
}

template <typename T>
void DeviceListModel::choose(T &member, const T &value)
{
    if (member == value)
        return;
    member = value;
    Q_EMIT changed();
    update();
}

void DeviceListModel::setKinds(const QStringList &kinds) { choose(m_kinds, kinds); }
void DeviceListModel::setParentDevice(const QString &parent) { choose(m_parent, parent); }
void DeviceListModel::setTypes(const QStringList &types) { choose(m_types, types); }
void DeviceListModel::setMainMetric(const QString &metric) { choose(m_mainMetric, metric); }
void DeviceListModel::setExcludedTypes(const QStringList &types) { choose(m_excludedTypes, types); }
void DeviceListModel::setSearch(const QString &words) { choose(m_search, words); }
void DeviceListModel::setSortMetric(const QString &metric) { choose(m_sortMetric, metric); }
void DeviceListModel::setDescending(bool descending) { choose(m_descending, descending); }

int DeviceListModel::rowOf(const QString &id) const
{
    const auto found = std::ranges::find(rows(), id, &DeviceRow::id);
    return found == rows().cend() ? -1 : int(found - rows().cbegin());
}

bool DeviceListModel::wanted(const client::Device &device) const
{
    if (!m_kinds.contains(device.kind) || (!m_parent.isEmpty() && device.parent != m_parent))
        return false;
    if (!m_excludedTypes.isEmpty() && m_excludedTypes.contains(typeOf(device.readings)))
        return false;
    if (!m_types.isEmpty() && !m_types.contains(typeOf(device.readings)))
        return false;
    if (!m_mainMetric.isEmpty() && (device.readings.isEmpty() || device.readings.front().id != m_mainMetric))
        return false;
    const QString words = m_search.trimmed();
    return words.isEmpty() || device.name.contains(words, Qt::CaseInsensitive)
           || std::ranges::any_of(device.readings, [&](const client::Reading &reading) {
                  const client::MetricInfo info = infoOf(reading.id);
                  return isPublic(reading, info) && shownText(reading, info).contains(words, Qt::CaseInsensitive);
              });
}

void DeviceListModel::order(QList<DeviceRow> &rows) const
{
    const auto place = [this](const DeviceRow &row) { return m_kinds.indexOf(row.kind); };
    if (m_sortMetric.isEmpty()) {
        std::ranges::stable_sort(rows, {}, place);
        return;
    }
    std::ranges::stable_sort(rows, [&](const DeviceRow &a, const DeviceRow &b) {
        if (place(a) != place(b))
            return place(a) < place(b);
        const client::Reading *const x = find(a.readings, m_sortMetric), *const y = find(b.readings, m_sortMetric);
        const bool knowsX = x != nullptr && x->status == client::ReadingStatus::Ok, knowsY = y != nullptr && y->status == client::ReadingStatus::Ok;
        if (knowsX != knowsY)
            return knowsX;  // what has no value is last, whichever way the list is sorted
        if (knowsX && x->value != y->value) {
            const bool numbers = x->value.typeId() == QMetaType::Double && y->value.typeId() == QMetaType::Double;
            const bool less = numbers ? x->value.toDouble() < y->value.toDouble() : x->value.toString().compare(y->value.toString(), Qt::CaseInsensitive) < 0;
            return less != m_descending;
        }
        const int byName = a.name.compare(b.name, Qt::CaseInsensitive);
        return m_sortMetric == u"name" && m_descending ? byName > 0 : byName < 0;
    });
}

void DeviceListModel::update(bool refreshAll)
{
    const int before = count();
    QList<DeviceRow> found;
    for (const client::Device &device : Session::instance().devices())
        if (wanted(device))
            found.append({device.id, device.kind, device.parent, device.name, device.readings});
    order(found);
    sync(std::move(found), refreshAll);
    if (count() != before)
        Q_EMIT countChanged();
}

QVariant DeviceListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const DeviceRow &row = rows()[index.row()];
    // The most telling one: the first that is meant for people.
    const auto shown = std::ranges::find_if(row.readings, [](const client::Reading &reading) { return infoOf(reading.id).section != kInternal; });
    const client::Reading main = shown == row.readings.cend() ? client::Reading() : *shown;
    switch (role) {
    case DeviceIdRole: return row.id;
    case KindRole: return row.kind;
    case Qt::DisplayRole:
    case NameRole: return row.name;
    case ParentRole: return row.parent;
    case MainValueRole: return main.id.isEmpty() ? QString() : shownText(main, infoOf(main.id));
    case MainNumberRole: return main.status == client::ReadingStatus::Ok ? main.value : QVariant();
    case MainMetricRole: return main.id;
    case SummaryRole: return summary(row);
    case TypeRole: return typeOf(row.readings);
    case CellsRole: return cells(row);
    }
    return {};
}

QHash<int, QByteArray> DeviceListModel::roleNames() const
{
    return {{DeviceIdRole, "deviceId"}, {KindRole, "kind"}, {NameRole, "name"}, {ParentRole, "parentId"}, {MainValueRole, "mainValue"},
            {MainNumberRole, "mainNumber"}, {MainMetricRole, "mainMetric"}, {SummaryRole, "summary"}, {TypeRole, "type"}, {CellsRole, "cells"}};
}

// ---- ReadingListModel

ReadingListModel::ReadingListModel(QObject *parent) : SyncedListModel(parent)
{
    connect(&Session::instance(), &Session::devicesChanged, this, [this] { update(); });
    connect(Session::instance().settings(), &Settings::changed, this, [this] { update(true); });
}

template <typename T>
void ReadingListModel::choose(T &member, const T &value)
{
    if (member == value)
        return;
    member = value;
    Q_EMIT changed();
    update();
}

void ReadingListModel::setDeviceId(const QString &id) { choose(m_deviceId, id); }
void ReadingListModel::setMetrics(const QStringList &metrics) { choose(m_metrics, metrics); }
void ReadingListModel::setSections(const QStringList &sections) { choose(m_sections, sections); }
void ReadingListModel::setHidden(const QStringList &metrics) { choose(m_hidden, metrics); }
void ReadingListModel::setOnlyKnown(bool onlyKnown) { choose(m_onlyKnown, onlyKnown); }

void ReadingListModel::update(bool refreshAll)
{
    const int before = count();
    const Session &session = Session::instance();
    const client::Device *const device = session.device(m_deviceId);
    QList<ReadingRow> wanted;
    for (const QString &name : std::as_const(m_metrics)) {
        const qsizetype slash = name.indexOf(u'/');
        const client::Device *const from = slash < 0 ? device : session.device(QStringView(name).first(slash));
        const QString metric = name.sliced(slash + 1);
        const client::Reading *const reading = from == nullptr ? nullptr : from->find(metric);
        if (reading != nullptr)
            wanted.append({*reading, infoOf(metric)});
        else if (!m_onlyKnown)
            wanted.append({{metric, device == nullptr ? client::ReadingStatus::Waiting : client::ReadingStatus::Unsupported, {}}, infoOf(metric)});
    }
    if (device != nullptr && (m_metrics.isEmpty() || !m_sections.isEmpty()))
        for (const client::Reading &reading : device->readings) {
            const client::MetricInfo info = infoOf(reading.id);
            if (info.section == kInternal || m_metrics.contains(reading.id) || m_hidden.contains(reading.id) || (!m_sections.isEmpty() && !m_sections.contains(info.section)))
                continue;
            wanted.append({reading, info});
        }
    // A speed with a kind of its own, "link.speed" with "link.speed.kind", is written in one line: "PCIe 4.0 ×4, 7.9 GB/s".
    if (device != nullptr)
        for (ReadingRow &row : wanted) {
            const client::Reading *const kind = device->find(row.reading.id + u".kind"_s);
            if (kind != nullptr && kind->status == client::ReadingStatus::Ok && row.reading.status == client::ReadingStatus::Ok)
                row.reading.value = i18nc("kind of connection, then its speed", "%1, %2", kind->value.toString(),
                                          client::formatReading(row.reading, row.info, Session::instance().settings()->units()));
        }
    // Without a connection there is no speed to report: say why.
    if (device != nullptr && device->find(u"net.state") != nullptr && device->find(u"net.state")->value.toString() == u"Not connected")
        for (ReadingRow &row : wanted)
            if (row.reading.id == u"net.link_speed" && row.reading.status != client::ReadingStatus::Ok)
                row.reading = {row.reading.id, client::ReadingStatus::Ok, i18n("Not connected")};
    sync(std::move(wanted), refreshAll);
    if (count() != before)
        Q_EMIT countChanged();
}

QVariant ReadingListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const ReadingRow &row = rows()[index.row()];
    switch (role) {
    case MetricRole: return row.info.id;
    case Qt::DisplayRole:
    case LabelRole: return row.info.label;
    case ValueRole: return shownText(row.reading, row.info);
    case NumberRole: return row.reading.status == client::ReadingStatus::Ok ? row.reading.value : QVariant();
    case UnitRole: return client::shownUnit(row.info);
    case StatusRole: return int(row.reading.status);
    case PrivateRole: return row.info.access == u"private" && row.reading.status == client::ReadingStatus::Ok;
    case HelpRole: return row.info.help;
    case SourceRole: return row.info.source;
    }
    return {};
}

QHash<int, QByteArray> ReadingListModel::roleNames() const
{
    return {{MetricRole, "metric"}, {LabelRole, "label"}, {ValueRole, "value"}, {NumberRole, "number"}, {UnitRole, "unit"},
            {StatusRole, "status"}, {PrivateRole, "isPrivate"}, {HelpRole, "help"}, {SourceRole, "source"}};
}

// ---- DeviceRef

DeviceRef::DeviceRef(QObject *parent) : QObject(parent)
{
    connect(&Session::instance(), &Session::devicesChanged, this, &DeviceRef::update);
}

void DeviceRef::setDevice(const QString &device)
{
    if (device == m_wanted)
        return;
    m_wanted = device;
    Q_EMIT changed();
    update();
}

const client::Device *DeviceRef::find() const
{
    const QList<client::Device> &devices = Session::instance().devices();
    if (m_wanted.startsWith(kNamed)) {
        const QStringView rest = QStringView(m_wanted).sliced(kNamed.size());
        const qsizetype colon = rest.indexOf(u':');
        const auto found = std::ranges::find_if(devices, [&](const client::Device &device) {
            return colon > 0 && device.kind == rest.first(colon) && device.name == rest.sliced(colon + 1);
        });
        return found == devices.cend() ? nullptr : &*found;
    }
    if (!m_wanted.startsWith(kFirst))
        return Session::instance().device(m_wanted);
    for (const QStringView kind : QStringView(m_wanted).sliced(kFirst.size()).split(u',')) {
        const client::Device *first = nullptr;
        for (const client::Device &candidate : devices) {
            if (candidate.kind != kind)
                continue;
            const client::Reading *const state = candidate.find(u"net.state");
            if (state == nullptr || state->value.toString() == u"Connected")
                return &candidate;
            if (first == nullptr)
                first = &candidate;
        }
        if (first != nullptr)
            return first;
    }
    return nullptr;
}

void DeviceRef::update()
{
    const client::Device *const device = find();
    const client::Device now = device == nullptr ? client::Device{} : *device;
    const QString type = typeOf(now.readings);
    if (std::tie(now.id, now.name, now.kind, type) == std::tie(m_id, m_name, m_kind, m_type))
        return;
    m_id = now.id;
    m_name = now.name;
    m_kind = now.kind;
    m_type = type;
    Q_EMIT changed();
}

// ---- ReadingRef

ReadingRef::ReadingRef(QObject *parent) : QObject(parent), m_value(u"—"_s)
{
    connect(&Session::instance(), &Session::devicesChanged, this, &ReadingRef::update);
    connect(Session::instance().settings(), &Settings::changed, this, &ReadingRef::update);
}

void ReadingRef::setDevice(const QString &device)
{
    if (std::exchange(m_device, device) != device)
        update();
}

void ReadingRef::setMetric(const QString &metric)
{
    if (std::exchange(m_metric, metric) != metric)
        update();
}

void ReadingRef::update()
{
    const client::Device *const device = Session::instance().device(m_device);
    const client::Reading *const reading = device == nullptr ? nullptr : device->find(m_metric);
    client::Reading now = reading != nullptr ? *reading : client::Reading{m_metric, device == nullptr ? client::ReadingStatus::Waiting : client::ReadingStatus::Unsupported, {}};
    client::MetricInfo info = infoOf(m_metric);
    const QString value = now.status == client::ReadingStatus::Ok ? shownText(now, info) : u"—"_s;
    if (now == m_reading && info == m_info && value == m_value)
        return;
    m_reading = std::move(now);
    m_info = std::move(info);
    m_value = value;
    Q_EMIT changed();
}

}  // namespace argussweep::app
