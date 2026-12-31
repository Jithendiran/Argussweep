// Devices and their readings for the pages. The same few models serve every kind of hardware.
//
// None of them ever starts over: when new readings arrive, only the rows and values that differ are reported. A page that
// is built on them therefore changes a number in its place and is never drawn anew.
#pragma once
#include "list_sync.h"
#include "session.h"

#include <qqmlintegration.h>

namespace argussweep::app {

struct DeviceRow {
    QString id, kind, parent, name;
    QList<client::Reading> readings;  // the first is the most telling one
    bool operator==(const DeviceRow &) const = default;
};
struct DeviceRowId {
    QString operator()(const DeviceRow &row) const { return row.id; }
};

// All devices of some kinds, for lists, tables and the choice of a device.
class DeviceListModel : public SyncedListModel<DeviceRow, DeviceRowId> {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList kinds MEMBER m_kinds WRITE setKinds NOTIFY changed)  // also the order of the rows
    Q_PROPERTY(QString parentDevice MEMBER m_parent WRITE setParentDevice NOTIFY changed)
    Q_PROPERTY(QStringList types MEMBER m_types WRITE setTypes NOTIFY changed)  // only these codes of "device.type"; empty: any
    Q_PROPERTY(QStringList excludedTypes MEMBER m_excludedTypes WRITE setExcludedTypes NOTIFY changed)
    Q_PROPERTY(QString mainMetric MEMBER m_mainMetric WRITE setMainMetric NOTIFY changed)  // only devices that measure this
    // Words to look for in the name and in every reading that is shown as text.
    Q_PROPERTY(QString search MEMBER m_search WRITE setSearch NOTIFY changed)
    // The reading the rows are ordered by, or "name". Empty: the order of the service.
    Q_PROPERTY(QString sortMetric MEMBER m_sortMetric WRITE setSortMetric NOTIFY changed)
    Q_PROPERTY(bool descending MEMBER m_descending WRITE setDescending NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { DeviceIdRole = Qt::UserRole, KindRole, NameRole, ParentRole, MainValueRole, MainNumberRole, MainMetricRole, SummaryRole, TypeRole, CellsRole };
    explicit DeviceListModel(QObject *parent = nullptr);
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const { return int(rows().size()); }
    void setKinds(const QStringList &kinds);
    void setParentDevice(const QString &parent);
    void setTypes(const QStringList &types);
    void setExcludedTypes(const QStringList &types);
    void setMainMetric(const QString &metric);
    void setSearch(const QString &words);
    void setSortMetric(const QString &metric);
    void setDescending(bool descending);
    Q_INVOKABLE [[nodiscard]] QString idAt(int row) const { return rows().value(row).id; }
    // The row of a device, or -1.
    Q_INVOKABLE [[nodiscard]] int rowOf(const QString &id) const;

Q_SIGNALS:
    void changed();
    void countChanged();

private:
    // Takes over a new option; the rows follow.
    template <typename T>
    void choose(T &member, const T &value);
    // Reads the session's devices again and reports what is different.
    void update(bool refreshAll = false);
    // Whether a device passes the kinds, types, parent and search that were set.
    [[nodiscard]] bool wanted(const client::Device &device) const;
    // Sorts by the chosen reading; without one the order of the service stays.
    void order(QList<DeviceRow> &rows) const;

    QStringList m_kinds, m_types, m_excludedTypes;
    QString m_parent, m_mainMetric, m_search, m_sortMetric;
    bool m_descending = false;
};

struct ReadingRow {
    client::Reading reading;
    client::MetricInfo info;
    bool operator==(const ReadingRow &) const = default;
};
struct ReadingRowId {
    QString operator()(const ReadingRow &row) const { return row.info.id; }
};

// The readings of one device as a list. Which ones: `metrics` in that order, then every other one of the `sections`.
// Without either: all of them. A new line in core/metrics.def therefore appears by itself on every page with its section.
class ReadingListModel : public SyncedListModel<ReadingRow, ReadingRowId> {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString deviceId MEMBER m_deviceId WRITE setDeviceId NOTIFY changed)
    Q_PROPERTY(QStringList metrics MEMBER m_metrics WRITE setMetrics NOTIFY changed)    // "cpu/system.load": of another device
    Q_PROPERTY(QStringList sections MEMBER m_sections WRITE setSections NOTIFY changed)  // ids of Section in core/metrics.h
    Q_PROPERTY(QStringList hidden MEMBER m_hidden WRITE setHidden NOTIFY changed)        // shown elsewhere on the page
    // Leaves out what this device has no reading for, instead of saying "Not reported".
    Q_PROPERTY(bool onlyKnown MEMBER m_onlyKnown WRITE setOnlyKnown NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { MetricRole = Qt::UserRole, LabelRole, ValueRole, NumberRole, UnitRole, StatusRole, PrivateRole, HelpRole, SourceRole };
    explicit ReadingListModel(QObject *parent = nullptr);
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const { return int(rows().size()); }
    void setDeviceId(const QString &id);
    void setMetrics(const QStringList &metrics);
    void setSections(const QStringList &sections);
    void setHidden(const QStringList &metrics);
    void setOnlyKnown(bool onlyKnown);

Q_SIGNALS:
    void changed();
    void countChanged();

private:
    // Takes over a new option; the rows follow.
    template <typename T>
    void choose(T &member, const T &value);
    // Reads the device again and reports the rows that are different.
    void update(bool refreshAll = false);

    QString m_deviceId;
    QStringList m_metrics, m_sections, m_hidden;
    bool m_onlyKnown = false;
};

// Follows one device. "first:gpu" stands for the first device of a kind, whatever it is called on this computer, and
// "first:camera,audio-input" for the first of several kinds. For the network it is the first adapter that is connected.
// "named:volume:/" is the device of a kind with that name.
class DeviceRef : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString device MEMBER m_wanted WRITE setDevice NOTIFY changed)
    Q_PROPERTY(QString deviceId READ deviceId NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QString type READ type NOTIFY changed)  // the code that chooses its icon
public:
    explicit DeviceRef(QObject *parent = nullptr);
    [[nodiscard]] QString deviceId() const { return m_id; }
    [[nodiscard]] QString name() const { return m_name; }
    [[nodiscard]] QString kind() const { return m_kind; }
    [[nodiscard]] QString type() const { return m_type; }
    void setDevice(const QString &device);

Q_SIGNALS:
    void changed();

private:
    // Looks for the device again, and says something only when it is another one or has changed.
    void update();
    // The device meant by `device`; nullptr when this computer has none.
    [[nodiscard]] const client::Device *find() const;
    QString m_wanted, m_id, m_name, m_kind, m_type;
};

// One reading of one device: a tile, a number beside a graph. Says something only when the reading is different.
class ReadingRef : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString device MEMBER m_device WRITE setDevice NOTIFY changed)
    Q_PROPERTY(QString metric MEMBER m_metric WRITE setMetric NOTIFY changed)
    Q_PROPERTY(QString value READ value NOTIFY changed)      // as text, with its unit; "—" when there is none
    Q_PROPERTY(double number READ number NOTIFY changed)     // 0 when there is none: see `known`
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(int status READ status NOTIFY changed)
    Q_PROPERTY(QString label READ label NOTIFY changed)
    Q_PROPERTY(QString help READ help NOTIFY changed)
    Q_PROPERTY(QString unit READ unit NOTIFY changed)
public:
    explicit ReadingRef(QObject *parent = nullptr);
    [[nodiscard]] QString value() const { return m_value; }
    [[nodiscard]] double number() const { return known() ? m_reading.value.toDouble() : 0; }
    [[nodiscard]] bool known() const { return m_reading.status == client::ReadingStatus::Ok; }
    [[nodiscard]] int status() const { return int(m_reading.status); }
    [[nodiscard]] QString label() const { return m_info.label; }
    [[nodiscard]] QString help() const { return m_info.help; }
    [[nodiscard]] QString unit() const { return client::shownUnit(m_info); }
    void setDevice(const QString &device);
    void setMetric(const QString &metric);

Q_SIGNALS:
    void changed();

private:
    // Takes the value again and says something only when it is different.
    void update();
    QString m_device, m_metric, m_value;
    client::Reading m_reading;
    client::MetricInfo m_info;
};

}  // namespace argussweep::app
