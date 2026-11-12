#include "ui/LibraryModels.h"

#include <algorithm>

namespace pulse::ui {

// --- LibraryEntryModel -----------------------------------------------------------------------

LibraryEntryModel::LibraryEntryModel(QObject* parent) : QAbstractListModel(parent) {}

int LibraryEntryModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant LibraryEntryModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count()) {
        return {};
    }
    const LibraryEntry& e = m_entries[static_cast<std::size_t>(index.row())];
    switch (role) {
    case KindRole:
        return e.kind;
    case LabelRole:
        return e.label;
    case KeyRole:
        return e.key;
    case DetailRole:
        return e.detail;
    case IdRole:
        return e.id;
    case CountRole:
        return e.count;
    case ExtraRole:
        return e.extra;
    case YearRole:
        return e.year;
    default:
        return {};
    }
}

QHash<int, QByteArray> LibraryEntryModel::roleNames() const {
    return {
        {KindRole, "kind"},  {LabelRole, "label"},  {KeyRole, "key"},      {DetailRole, "detail"},
        {IdRole, "entryId"}, {CountRole, "tracks"}, {ExtraRole, "albums"}, {YearRole, "year"},
    };
}

const LibraryEntry& LibraryEntryModel::entry(int row) const {
    static const LibraryEntry none;
    return row >= 0 && row < count() ? m_entries[static_cast<std::size_t>(row)] : none;
}

void LibraryEntryModel::setEntries(std::vector<LibraryEntry> entries) {
    const int before = count();
    beginResetModel();
    m_entries = std::move(entries);
    endResetModel();
    if (count() != before) {
        emit countChanged();
    }
}

// --- LibraryTrackModel -----------------------------------------------------------------------

LibraryTrackModel::LibraryTrackModel(QObject* parent) : QAbstractListModel(parent) {}

int LibraryTrackModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant LibraryTrackModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count()) {
        return {};
    }
    const Row& row = m_rows[static_cast<std::size_t>(index.row())];
    switch (role) {
    case TitleRole:
        return row.track.title;
    case ArtistRole:
        return row.track.artist;
    case AlbumRole:
        return row.track.album;
    case TrackNoRole:
        return row.track.trackNo;
    case YearRole:
        return row.track.year;
    case DurationRole:
        return static_cast<double>(row.track.durationMs) / 1000.0;
    case PathRole:
        return row.track.path;
    case StatRole:
        return row.track.stat;
    case SelectedRole:
        return row.selected;
    default:
        return {};
    }
}

QHash<int, QByteArray> LibraryTrackModel::roleNames() const {
    return {
        {TitleRole, "title"},     {ArtistRole, "artist"}, {AlbumRole, "album"},
        {TrackNoRole, "trackNo"}, {YearRole, "year"},     {DurationRole, "duration"},
        {PathRole, "path"},       {StatRole, "stat"},     {SelectedRole, "selected"},
    };
}

void LibraryTrackModel::setTracks(QList<pulse::library::TrackRow> tracks) {
    QSet<qint64> kept;
    for (const Row& row : m_rows) {
        if (row.selected) {
            kept.insert(row.track.id);
        }
    }
    const int selectedBefore = m_selectedCount;
    const int countBefore = count();
    const qint64 totalBefore = m_totalMs;

    beginResetModel();
    m_rows.clear();
    m_rows.reserve(static_cast<std::size_t>(tracks.size()));
    m_selectedCount = 0;
    m_totalMs = 0;
    for (pulse::library::TrackRow& track : tracks) {
        Row row;
        row.selected = kept.contains(track.id);
        m_selectedCount += row.selected ? 1 : 0;
        m_totalMs += track.durationMs;
        row.track = std::move(track);
        m_rows.push_back(std::move(row));
    }
    m_anchor = -1;
    endResetModel();

    if (count() != countBefore || m_totalMs != totalBefore) {
        emit countChanged();
    }
    if (m_selectedCount != selectedBefore) {
        emit selectionChanged();
    }
}

void LibraryTrackModel::setSelected(int first, int last, bool selected) {
    int changedFirst = -1;
    int changedLast = -1;
    for (int row = std::max(first, 0); row <= std::min(last, count() - 1); ++row) {
        Row& entry = m_rows[static_cast<std::size_t>(row)];
        if (entry.selected == selected) {
            continue;
        }
        entry.selected = selected;
        m_selectedCount += selected ? 1 : -1;
        changedFirst = changedFirst < 0 ? row : changedFirst;
        changedLast = row;
    }
    if (changedFirst >= 0) {
        emit dataChanged(index(changedFirst), index(changedLast), {SelectedRole});
        emit selectionChanged();
    }
}

void LibraryTrackModel::click(int row, bool ctrl, bool shift) {
    if (row < 0 || row >= count()) {
        return;
    }
    if (shift && m_anchor >= 0 && m_anchor < count()) {
        const int first = std::min(m_anchor, row);
        const int last = std::max(m_anchor, row);
        if (!ctrl) {
            setSelected(0, first - 1, false);
            setSelected(last + 1, count() - 1, false);
        }
        setSelected(first, last, true);
        return; // the anchor stays, so the range can be stretched again
    }
    if (ctrl) {
        const bool now = m_rows[static_cast<std::size_t>(row)].selected;
        setSelected(row, row, !now);
    } else {
        setSelected(0, row - 1, false);
        setSelected(row + 1, count() - 1, false);
        setSelected(row, row, true);
    }
    m_anchor = row;
}

void LibraryTrackModel::selectAll() {
    setSelected(0, count() - 1, true);
}

void LibraryTrackModel::clearSelection() {
    setSelected(0, count() - 1, false);
}

QList<int> LibraryTrackModel::selectedRows() const {
    QList<int> rows;
    rows.reserve(m_selectedCount);
    for (int row = 0; row < count(); ++row) {
        if (m_rows[static_cast<std::size_t>(row)].selected) {
            rows.append(row);
        }
    }
    return rows;
}

QStringList LibraryTrackModel::pathsOf(const QList<int>& rows) const {
    QStringList paths;
    paths.reserve(rows.size());
    for (const int row : rows) {
        if (row >= 0 && row < count()) {
            paths.append(m_rows[static_cast<std::size_t>(row)].track.path);
        }
    }
    return paths;
}

QStringList LibraryTrackModel::allPaths() const {
    QStringList paths;
    paths.reserve(count());
    for (const Row& row : m_rows) {
        paths.append(row.track.path);
    }
    return paths;
}

} // namespace pulse::ui
