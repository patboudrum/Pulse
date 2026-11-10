#include "ui/PlaylistModel.h"

#include "metadata/TagReader.h"
#include "ui/FsPath.h"
#include "ui/PlayerController.h"

#include <QCollator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJSEngine>
#include <QQmlEngine>

#include <algorithm>
#include <numeric>
#include <random>

namespace pulse::ui {

namespace {

PlaylistModel* g_instance = nullptr;

/// How long the background reader keeps the UI thread each time, and how often it comes back.
constexpr int kLoadSliceMs = 5;
constexpr int kLoadIntervalMs = 10;

} // namespace

PlaylistModel::PlaylistModel(PlayerController& player, QObject* parent)
    : QAbstractListModel(parent), m_player(player) {
    g_instance = this;
    m_rows.resize(static_cast<std::size_t>(player.queueLength()));
    m_current = player.currentIndex();
    connect(&player, &PlayerController::tracksReset, this, &PlaylistModel::onReset);
    connect(&player, &PlayerController::tracksInserted, this, &PlaylistModel::onInserted);
    connect(&player, &PlayerController::tracksRemoved, this, &PlaylistModel::onRemoved);
    connect(&player, &PlayerController::tracksReordered, this, &PlaylistModel::onReordered);
    connect(&player, &PlayerController::queueChanged, this, &PlaylistModel::updateCurrent);
    m_loader.setInterval(kLoadIntervalMs);
    connect(&m_loader, &QTimer::timeout, this, &PlaylistModel::loadSome);
    recomputeTotals();
    publishTotals();
    kickLoader();
}

PlaylistModel::~PlaylistModel() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

PlaylistModel* PlaylistModel::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

int PlaylistModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> PlaylistModel::roleNames() const {
    return {
        {TitleRole, "title"},       {DurationRole, "duration"}, {PathRole, "path"},
        {SelectedRole, "selected"}, {CurrentRole, "current"},
    };
}

void PlaylistModel::loadInfo(int row) const {
    Row& entry = m_rows[static_cast<std::size_t>(row)];
    if (entry.loaded) {
        return;
    }
    entry.loaded = true;
    const QString path = m_player.trackPath(row);
    const QString fileName = QFileInfo(path).completeBaseName();
    // Tags are informational: a file TagLib cannot read is listed by its name.
    const auto meta = metadata::readMetadata(toFilesystemPath(path));
    const QString title = meta ? QString::fromStdString(meta->title) : QString();
    const QString artist = meta ? QString::fromStdString(meta->artist) : QString();
    if (title.isEmpty()) {
        entry.title = fileName.isEmpty() ? path : fileName;
    } else {
        entry.title = artist.isEmpty() ? title : artist + QStringLiteral(" – ") + title;
    }
    entry.seconds = meta && meta->durationMs > 0 ? meta->durationMs / 1000.0 : -1.0;
    ++m_loadedCount;
    if (entry.seconds > 0.0) {
        m_totalSeconds += entry.seconds;
    }
}

QVariant PlaylistModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.parent().isValid() || index.row() < 0 || index.row() >= count()) {
        return {};
    }
    const int row = index.row();
    switch (role) {
    case TitleRole:
        loadInfo(row);
        return m_rows[static_cast<std::size_t>(row)].title;
    case DurationRole:
        loadInfo(row);
        return m_rows[static_cast<std::size_t>(row)].seconds;
    case PathRole:
        return m_player.trackPath(row);
    case SelectedRole:
        return m_rows[static_cast<std::size_t>(row)].selected;
    case CurrentRole:
        return row == m_current;
    default:
        break;
    }
    return {};
}

// --- selection -----------------------------------------------------------------------------

void PlaylistModel::setSelected(int first, int last, bool selected) {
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

void PlaylistModel::click(int row, bool ctrl, bool shift) {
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

void PlaylistModel::selectAll() {
    setSelected(0, count() - 1, true);
}

void PlaylistModel::clearSelection() {
    setSelected(0, count() - 1, false);
}

QList<int> PlaylistModel::selectedRows() const {
    QList<int> rows;
    rows.reserve(m_selectedCount);
    for (int row = 0; row < count(); ++row) {
        if (m_rows[static_cast<std::size_t>(row)].selected) {
            rows.append(row);
        }
    }
    return rows;
}

// --- edits ---------------------------------------------------------------------------------

void PlaylistModel::removeSelected() {
    if (m_selectedCount > 0) {
        m_player.removeTracks(selectedRows());
    }
}

bool PlaylistModel::moveSelectedTo(int slot) {
    if (m_selectedCount == 0) {
        return false;
    }
    slot = std::clamp(slot, 0, count());
    QList<int> before;
    QList<int> moving;
    QList<int> after;
    for (int row = 0; row < count(); ++row) {
        if (m_rows[static_cast<std::size_t>(row)].selected) {
            moving.append(row);
        } else {
            (row < slot ? before : after).append(row);
        }
    }
    return m_player.reorderTracks(before + moving + after);
}

bool PlaylistModel::sortBy(SortKey key) {
    const int rows = count();
    if (rows < 2) {
        return false;
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    std::vector<int> order(static_cast<std::size_t>(rows));
    std::iota(order.begin(), order.end(), 0);
    if (key == SortByDuration) {
        std::vector<double> length(order.size());
        for (int row = 0; row < rows; ++row) {
            loadInfo(row);
            const double seconds = m_rows[static_cast<std::size_t>(row)].seconds;
            // Unknown lengths go after every known one.
            length[static_cast<std::size_t>(row)] = seconds < 0.0 ? 1e300 : seconds;
        }
        std::stable_sort(order.begin(), order.end(), [&length](int a, int b) {
            return length[static_cast<std::size_t>(a)] < length[static_cast<std::size_t>(b)];
        });
    } else {
        QStringList text;
        text.reserve(rows);
        for (int row = 0; row < rows; ++row) {
            switch (key) {
            case SortByTitle:
                loadInfo(row);
                text.append(m_rows[static_cast<std::size_t>(row)].title);
                break;
            case SortByFileName:
                text.append(QFileInfo(m_player.trackPath(row)).fileName());
                break;
            case SortByPath:
            case SortByDuration:
                text.append(m_player.trackPath(row));
                break;
            }
        }
        std::stable_sort(order.begin(), order.end(), [&collator, &text](int a, int b) {
            return collator.compare(text.at(a), text.at(b)) < 0;
        });
    }
    return m_player.reorderTracks(QList<int>(order.begin(), order.end()));
}

bool PlaylistModel::reverse() {
    const int rows = count();
    if (rows < 2) {
        return false;
    }
    QList<int> order(rows);
    std::iota(order.rbegin(), order.rend(), 0);
    return m_player.reorderTracks(order);
}

bool PlaylistModel::randomize() {
    const int rows = count();
    if (rows < 2) {
        return false;
    }
    QList<int> order(rows);
    std::iota(order.begin(), order.end(), 0);
    std::mt19937 random{std::random_device{}()};
    std::shuffle(order.begin(), order.end(), random);
    return m_player.reorderTracks(order);
}

bool PlaylistModel::save(const QUrl& file) {
    QList<playlist::PlaylistEntry> entries;
    entries.reserve(count());
    for (int row = 0; row < count(); ++row) {
        loadInfo(row);
        const Row& entry = m_rows[static_cast<std::size_t>(row)];
        entries.append({m_player.trackPath(row), entry.title, entry.seconds});
    }
    return m_player.savePlaylist(file, entries);
}

// --- totals --------------------------------------------------------------------------------

void PlaylistModel::recomputeTotals() {
    m_loadedCount = 0;
    m_totalSeconds = 0.0;
    for (const Row& row : m_rows) {
        if (row.loaded) {
            ++m_loadedCount;
            m_totalSeconds += std::max(row.seconds, 0.0);
        }
    }
}

void PlaylistModel::publishTotals() {
    const bool complete = totalComplete();
    if (m_totalSeconds != m_publishedSeconds || complete != m_publishedComplete) {
        m_publishedSeconds = m_totalSeconds;
        m_publishedComplete = complete;
        emit totalChanged();
    }
}

void PlaylistModel::kickLoader() {
    m_loadCursor = 0;
    if (!totalComplete() && !m_loader.isActive()) {
        m_loader.start();
    }
}

void PlaylistModel::loadSome() {
    QElapsedTimer clock;
    clock.start();
    do {
        if (m_loadCursor >= count()) {
            break;
        }
        loadInfo(m_loadCursor++);
    } while (clock.elapsed() < kLoadSliceMs);
    publishTotals();
    if (totalComplete()) {
        m_loader.stop();
    } else if (m_loadCursor >= count()) {
        m_loadCursor = 0; // rows the view read in the meantime are skipped at once
    }
}

// --- following the queue ---------------------------------------------------------------------

void PlaylistModel::recount() {
    m_selectedCount = static_cast<int>(
        std::count_if(m_rows.begin(), m_rows.end(), [](const Row& row) { return row.selected; }));
}

void PlaylistModel::onReset() {
    const int oldCount = count();
    const int oldSelected = m_selectedCount;
    beginResetModel();
    m_rows.assign(static_cast<std::size_t>(m_player.queueLength()), Row{});
    m_selectedCount = 0;
    m_anchor = -1;
    m_current = m_player.currentIndex();
    endResetModel();
    recomputeTotals();
    publishTotals();
    kickLoader();
    if (count() != oldCount) {
        emit countChanged();
    }
    if (oldSelected != 0) {
        emit selectionChanged();
    }
    emit currentRowChanged();
}

void PlaylistModel::onInserted(int first, int added) {
    if (added <= 0 || first < 0 || first > count()) {
        return;
    }
    beginInsertRows({}, first, first + added - 1);
    m_rows.insert(m_rows.begin() + first, static_cast<std::size_t>(added), Row{});
    endInsertRows();
    if (m_anchor >= first) {
        m_anchor += added;
    }
    emit countChanged();
    publishTotals();
    kickLoader();
}

void PlaylistModel::onRemoved(const QList<int>& rows) {
    // Whole runs of neighbouring rows at once, from the bottom so that the numbers stay valid.
    int end = static_cast<int>(rows.size());
    while (end > 0) {
        int begin = end - 1;
        while (begin > 0 && rows.at(begin - 1) == rows.at(begin) - 1) {
            --begin;
        }
        const int first = rows.at(begin);
        const int last = rows.at(end - 1);
        if (first >= 0 && last < count()) {
            beginRemoveRows({}, first, last);
            m_rows.erase(m_rows.begin() + first, m_rows.begin() + last + 1);
            endRemoveRows();
        }
        end = begin;
    }
    const int oldSelected = m_selectedCount;
    recount();
    recomputeTotals();
    m_anchor = -1;
    emit countChanged();
    publishTotals();
    if (m_selectedCount != oldSelected) {
        emit selectionChanged();
    }
}

void PlaylistModel::onReordered(const QList<int>& permutation) {
    if (permutation.size() != count()) {
        return;
    }
    emit layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);
    std::vector<Row> rows;
    rows.reserve(m_rows.size());
    QList<int> newRow(permutation.size(), 0); // old row -> new row
    for (int position = 0; position < permutation.size(); ++position) {
        rows.push_back(std::move(m_rows[static_cast<std::size_t>(permutation.at(position))]));
        newRow[permutation.at(position)] = position;
    }
    m_rows = std::move(rows);
    const QModelIndexList oldIndexes = persistentIndexList();
    QModelIndexList newIndexes;
    newIndexes.reserve(oldIndexes.size());
    for (const QModelIndex& old : oldIndexes) {
        newIndexes.append(index(newRow.at(old.row()), old.column()));
    }
    changePersistentIndexList(oldIndexes, newIndexes);
    m_loadCursor = 0;
    if (m_anchor >= 0) {
        m_anchor = newRow.at(m_anchor);
    }
    emit layoutChanged({}, QAbstractItemModel::VerticalSortHint);
}

void PlaylistModel::updateCurrent() {
    const int now = m_player.currentIndex();
    if (now == m_current) {
        return;
    }
    const int before = m_current;
    m_current = now;
    for (const int row : {before, now}) {
        if (row >= 0 && row < count()) {
            emit dataChanged(index(row), index(row), {CurrentRole});
        }
    }
    emit currentRowChanged();
}

} // namespace pulse::ui
