#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <QtQml/qqmlregistration.h>

#include <vector>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

class PlayerController;

/// The playlist as the list view sees it (singleton `Playlist`, module `Pulse.Ui`): one row per
/// entry of the player's queue, with the text to show, the duration, whether the row is selected
/// and whether it is the track that is loaded.
///
/// The queue itself — paths, playing order — belongs to `PlayerController`; this class follows it
/// (through the `tracks*` signals), adds what a list needs (the selection, the tags read lazily
/// for the rows that are actually displayed) and turns gestures into queue edits (`removeSelected`,
/// `moveSelectedTo`). The selection lives here, so it follows its rows through removals, insertions
/// and moves with no extra bookkeeping in the view.
///
/// Like `PlayerController`, it is created by the application and handed to QML through `create`.
class PlaylistModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Playlist)
    QML_SINGLETON

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    /// Row of the loaded track; -1 when none, or when it is no longer in the list.
    Q_PROPERTY(int currentRow READ currentRow NOTIFY currentRowChanged)
    /// Sum of the lengths of the tracks whose length is known (seconds). The tags of the whole list
    /// are read a few at a time in the background, so this grows after a list is loaded until
    /// `totalComplete` says every track has been looked at.
    Q_PROPERTY(double totalSeconds READ totalSeconds NOTIFY totalChanged)
    Q_PROPERTY(bool totalComplete READ totalComplete NOTIFY totalChanged)

public:
    enum Role {
        /// "Artist – Title", the title alone, or the file name without tags (string).
        TitleRole = Qt::UserRole + 1,
        /// Length in seconds, -1 when the file has none to report (number).
        DurationRole,
        /// Where the file is (string).
        PathRole,
        SelectedRole,
        /// The row is the loaded track (bool).
        CurrentRole,
    };
    Q_ENUM(Role)

    /// What `sortBy` orders the list by.
    enum SortKey {
        SortByTitle,    ///< the text shown ("Artist – Title", or the file name without tags)
        SortByFileName, ///< the file's name, wherever it is
        SortByPath,     ///< the whole path: folder by folder
        SortByDuration, ///< shortest first; tracks of unknown length last
    };
    Q_ENUM(SortKey)

    explicit PlaylistModel(PlayerController& player, QObject* parent = nullptr);
    ~PlaylistModel() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static PlaylistModel* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }
    [[nodiscard]] int selectedCount() const { return m_selectedCount; }
    [[nodiscard]] int currentRow() const { return m_current; }
    [[nodiscard]] double totalSeconds() const { return m_totalSeconds; }
    [[nodiscard]] bool totalComplete() const { return m_loadedCount >= count(); }

    /// A click on @p row. Plain: select only it. @p ctrl: toggle it, keeping the rest. @p shift:
    /// select everything from the last plain / ctrl-clicked row to this one (replacing the
    /// selection, or adding to it with @p ctrl).
    Q_INVOKABLE void click(int row, bool ctrl = false, bool shift = false);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    /// The selected rows, ascending.
    Q_INVOKABLE QList<int> selectedRows() const;
    /// Takes the selected rows out of the queue (the loaded track, if among them, plays on).
    Q_INVOKABLE void removeSelected();
    /// Moves the selected rows, keeping their order, so that they sit just before the row that is
    /// now numbered @p slot (0 = top of the list, `count` = end). The selection moves with them.
    /// Returns false when nothing is selected or the queue refuses.
    Q_INVOKABLE bool moveSelectedTo(int slot);

    /// Puts the whole list in order by @p key (natural, case-insensitive: "2" before "10"; equal
    /// keys keep their places). The loaded track stays the loaded track; the selection follows its
    /// rows. Sorting by title or duration reads the tags of every track not yet read, which takes a
    /// moment on a long list. False when there is nothing to sort or the queue refuses.
    Q_INVOKABLE bool sortBy(SortKey key);
    /// Turns the list upside down.
    Q_INVOKABLE bool reverse();
    /// Puts the list in a random order, once (not the shuffle play mode, which leaves the list as
    /// it is).
    Q_INVOKABLE bool randomize();
    /// Writes the list to the playlist file @p file (format by extension), with the titles and
    /// lengths shown in the list. False, with the player's `errorString` set, on failure.
    Q_INVOKABLE bool save(const QUrl& file);

signals:
    void countChanged();
    void selectionChanged();
    void currentRowChanged();
    void totalChanged();

private:
    struct Row {
        bool selected = false;
        bool loaded = false; ///< `title` and `seconds` have been read
        QString title;
        double seconds = -1.0;
    };

    void loadInfo(int row) const;
    /// Applies @p selected to every row of [first, last] and tells the views; no signal when
    /// nothing changed.
    void setSelected(int first, int last, bool selected);
    void updateCurrent();
    void onReset();
    void onInserted(int first, int count);
    void onRemoved(const QList<int>& rows);
    void onReordered(const QList<int>& permutation);
    void recount();
    /// Rebuilds the loaded-rows count and the total from the rows (after rows come or go).
    void recomputeTotals();
    /// Tells the views when the total or its completeness changed since last time.
    void publishTotals();
    /// Starts the background reading of the tags that have not been read, if there are any.
    void kickLoader();
    /// Reads tags for a few milliseconds, then lets the event loop breathe.
    void loadSome();

    PlayerController& m_player;
    /// Mutable: the tags of a row are read when it is first asked for, from `data()`.
    mutable std::vector<Row> m_rows;
    int m_selectedCount = 0;
    int m_anchor = -1; ///< where a shift-click range starts
    int m_current = -1;

    // The totals are kept up to date by `loadInfo` itself (which `data()` also calls), hence
    // mutable.
    mutable int m_loadedCount = 0;
    mutable double m_totalSeconds = 0.0;
    double m_publishedSeconds = 0.0;
    bool m_publishedComplete = true;
    QTimer m_loader; ///< repeating: reads the tags of the rows nobody has asked for yet
    int m_loadCursor = 0;
};

} // namespace pulse::ui
