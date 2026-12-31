// Changes the rows of a list model into new rows with the fewest signals, so that the view keeps its
// scroll position, its selection and its open menus while the numbers change.
#pragma once
#include <QAbstractListModel>
#include <QSet>
#include <algorithm>
#include <utility>

namespace argussweep::app {

// `id(row)` names a row: equal ids are the same row at two moments. Ids must be unique and work in a QSet.
// Model needs to make beginInsertRows() and friends reachable: derive from SyncedListModel.
template <typename Row, typename IdOf>
class SyncedListModel : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;
    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }

protected:
    [[nodiscard]] const QList<Row> &rows() const { return m_rows; }
    // Turns the shown rows into `wanted` with the fewest changes: rows are removed, moved, added and updated one by one, so a
    // view never makes the others anew. `refreshAll` also reports rows that look the same, after a change of units.
    void sync(QList<Row> wanted, bool refreshAll = false)
    {
        const IdOf id;
        using Id = std::decay_t<decltype(id(wanted.front()))>;
        QSet<Id> keep;
        keep.reserve(wanted.size());
        for (const Row &row : wanted)
            keep.insert(id(row));
        for (int i = int(m_rows.size()) - 1; i >= 0; --i)
            if (!keep.contains(id(m_rows[i]))) {
                beginRemoveRows({}, i, i);
                m_rows.removeAt(i);
                endRemoveRows();
            }
        for (int i = 0; i < wanted.size(); ++i) {
            if (i < m_rows.size() && id(m_rows[i]) == id(wanted[i])) {
                continue;
            }
            const auto later = std::ranges::find_if(m_rows.cbegin() + std::min<qsizetype>(i, m_rows.size()), m_rows.cend(),
                                                    [&](const Row &row) { return id(row) == id(wanted[i]); });
            if (later != m_rows.cend()) {
                const int from = int(later - m_rows.cbegin());
                beginMoveRows({}, from, from, {}, i);
                m_rows.move(from, i);
                endMoveRows();
            } else {
                beginInsertRows({}, i, i);
                m_rows.insert(i, wanted[i]);
                endInsertRows();
            }
        }
        if constexpr (requires(const Row &a, const Row &b) { a == b; }) {
            int first = -1;
            for (int i = 0; i < wanted.size(); ++i) {
                if (refreshAll || !(std::as_const(m_rows)[i] == std::as_const(wanted)[i])) {
                    m_rows[i] = std::move(wanted[i]);
                    if (first < 0)
                        first = i;
                } else if (first >= 0) {
                    Q_EMIT this->dataChanged(index(first), index(i - 1));
                    first = -1;
                }
            }
            if (first >= 0)
                Q_EMIT this->dataChanged(index(first), index(int(m_rows.size()) - 1));
        } else {
            m_rows = std::move(wanted);
            if (!m_rows.isEmpty())
                Q_EMIT this->dataChanged(index(0), index(int(m_rows.size()) - 1));
        }
    }

private:
    QList<Row> m_rows;
};

}  // namespace argussweep::app
