// Everything about the chosen process.
#pragma once
#include "device_models.h"
#include "session.h"

#include <QTimer>
#include <qqmlintegration.h>

namespace argussweep::app {

// A list of the chosen process, one row for each file, connection, thread ... A model of its own, so that the view
// stays where it was scrolled to when the values change.
struct TextRow {
    int number = 0;
    QStringList cells;
};
struct TextRowId {
    int operator()(const TextRow &row) const { return row.number; }
};
class TextTableModel : public SyncedListModel<TextRow, TextRowId> {
    Q_OBJECT
    QML_ANONYMOUS
public:
    using SyncedListModel::SyncedListModel;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override { return {{Qt::DisplayRole, "cells"}}; }
    // Replaces the rows; rows that stay the same are left alone.
    void show(const QList<QStringList> &rows);
};

class ProcessInspector : public SyncedListModel<ReadingRow, ReadingRowId> {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap process READ process WRITE setProcess NOTIFY processChanged)
    Q_PROPERTY(bool active MEMBER m_active WRITE setActive NOTIFY processChanged)
    Q_PROPERTY(QString list MEMBER m_list WRITE setList NOTIFY listChanged)
    Q_PROPERTY(bool ended READ ended NOTIFY processChanged)
    Q_PROPERTY(bool waiting READ waiting NOTIFY listChanged)  // for the first answer
    Q_PROPERTY(bool needsAdmin READ needsAdmin NOTIFY listChanged)
    Q_PROPERTY(QStringList columns READ columns NOTIFY listChanged)
    Q_PROPERTY(argussweep::app::TextTableModel *table READ table CONSTANT)
    Q_PROPERTY(bool cut READ cut NOTIFY listChanged)
public:
    enum Role { MetricRole = Qt::UserRole, SectionRole, LabelRole, ValueRole, StatusRole, PrivateRole, HelpRole, SourceRole };
    explicit ProcessInspector(QObject *parent = nullptr);
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] QVariantMap process() const { return m_process; }
    void setProcess(const QVariantMap &process);
    void setActive(bool active);
    void setList(const QString &list);  // "" for the details, or threads, files, connections, environment, limits
    [[nodiscard]] bool ended() const { return m_ended; }
    [[nodiscard]] bool waiting() const { return m_waiting; }
    [[nodiscard]] bool needsAdmin() const { return m_needsAdmin; }
    [[nodiscard]] QStringList columns() const { return m_table.columns; }
    [[nodiscard]] TextTableModel *table() { return &m_rows; }
    [[nodiscard]] bool cut() const { return m_table.cut; }

Q_SIGNALS:
    void processChanged();
    void listChanged();

private:
    // Asks for the details or the list again.
    void refresh();
    // After a refusal of a question asked as the user: asks the helper instead, when unlocked. true: asked.
    bool retryThroughHelper(bool askedHelper);
    // Forgets everything read about the process: it may hold passwords.
    void clearSecrets();
    // Sorts the readings into groups and shows them.
    void showDetails(const QList<client::Reading> &readings);
    // What the table of processes shows too is taken from its list, as the two are read at different moments; and what
    // only the list knows is added: graphics memory and the files on drives.
    void takeFromList(QList<ReadingRow> &readings) const;

    QTimer m_timer;
    QVariantMap m_process;
    client::ProcessKey m_key;
    QString m_list;
    client::TextTable m_table;
    TextTableModel m_rows;
    bool m_active = false;
    bool m_ended = false;
    bool m_waiting = false;
    bool m_needsAdmin = false;
    bool m_protected = false;  // one's own, but Linux shows it only to the administrator
    bool m_pending = false;
    quint64 m_question = 0;  // answers to earlier questions are ignored
};

}  // namespace argussweep::app
