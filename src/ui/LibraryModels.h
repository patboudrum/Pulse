#pragma once

#include "library/LibraryQuery.h"

#include <QAbstractListModel>
#include <QList>
#include <QSet>
#include <QString>

#include <QtQml/qqmlregistration.h>

#include <vector>

namespace pulse::ui {

/// One row of the small lists of the library module (the sources tree, the Artist pane, the Album
/// pane). The rows are read-only; the controller replaces them all when the library changes.
struct LibraryEntry {
    /// "all" (the first row: "All music", "All artists", "All albums"), "unknown" (no artist / no
    /// album in the tags) or "item". The module words the first two itself (translated).
    QString kind = QStringLiteral("item");
    QString label;  ///< the name to show (empty for "all" and "unknown")
    QString key;    ///< what the controller filters by (an artist or album name)
    QString detail; ///< a tooltip: a folder's full path, an album's artist
    qint64 id = 0;  ///< a folder's row id
    int count = 0;  ///< tracks (role `tracks`)
    int extra = 0;  ///< an artist's albums (role `albums`)
    int year = 0;   ///< an album's year (0 = none)
};

/// A read-only list of `LibraryEntry`, for a `ListView`.
class LibraryEntryModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        KindRole = Qt::UserRole + 1,
        LabelRole,
        KeyRole,
        DetailRole,
        IdRole,
        CountRole,
        ExtraRole,
        YearRole,
    };
    Q_ENUM(Role)

    explicit LibraryEntryModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return static_cast<int>(m_entries.size()); }
    [[nodiscard]] const LibraryEntry& entry(int row) const;
    /// The row of the first entry for which @p matches is true, -1 if none.
    template <typename Pred> [[nodiscard]] int find(Pred matches) const {
        for (std::size_t i = 0; i < m_entries.size(); ++i) {
            if (matches(m_entries[i])) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void setEntries(std::vector<LibraryEntry> entries);

signals:
    void countChanged();

private:
    std::vector<LibraryEntry> m_entries;
};

/// The track table of the library module: one row per track that matches the current choice of
/// source, artist and album, with a selection like the playlist's (click / Ctrl / Shift).
///
/// The rows are replaced as a whole when the library or the choice changes; the selection is kept
/// for the tracks that are still there (a rescan that adds a file must not undo what the user is
/// selecting).
class LibraryTrackModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    /// Total length of the tracks listed (seconds).
    Q_PROPERTY(double totalSeconds READ totalSeconds NOTIFY countChanged)

public:
    enum Role {
        TitleRole = Qt::UserRole + 1,
        ArtistRole,
        AlbumRole,
        TrackNoRole,
        YearRole,
        /// Length in seconds, 0 when the tags give none.
        DurationRole,
        PathRole,
        /// What the view's extra column shows (`Library.statKind` says what it is): when the track
        /// was added or last played (ms since the epoch), or how many times it was played.
        StatRole,
        SelectedRole,
    };
    Q_ENUM(Role)

    explicit LibraryTrackModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }
    [[nodiscard]] int selectedCount() const { return m_selectedCount; }
    [[nodiscard]] double totalSeconds() const { return static_cast<double>(m_totalMs) / 1000.0; }

    /// Replaces the rows. Tracks that were selected and are still listed stay selected.
    void setTracks(QList<pulse::library::TrackRow> tracks);

    /// A click on @p row. Plain: select only it. @p ctrl: toggle it, keeping the rest. @p shift:
    /// select everything from the last plain / ctrl-clicked row to this one (replacing the
    /// selection, or adding to it with @p ctrl).
    Q_INVOKABLE void click(int row, bool ctrl = false, bool shift = false);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    /// The selected rows, ascending.
    Q_INVOKABLE QList<int> selectedRows() const;
    /// Where the files of @p rows are, in the order given (rows out of range are skipped).
    [[nodiscard]] QStringList pathsOf(const QList<int>& rows) const;
    /// Where the files of every row are.
    [[nodiscard]] QStringList allPaths() const;

signals:
    void countChanged();
    void selectionChanged();

private:
    struct Row {
        pulse::library::TrackRow track;
        bool selected = false;
    };

    void setSelected(int first, int last, bool selected);

    std::vector<Row> m_rows;
    int m_selectedCount = 0;
    int m_anchor = -1; ///< where a shift-click range starts
    qint64 m_totalMs = 0;
};

} // namespace pulse::ui
