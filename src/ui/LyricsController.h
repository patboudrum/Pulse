#pragma once

#include "lyrics/Lyrics.h"
#include "online/OnlineCache.h"
#include "online/OnlineClient.h"

#include <QAbstractListModel>
#include <QString>
#include <QThreadPool>
#include <QTimer>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

class PlayerController;

/// The lines of the lyrics being shown: one row each, with its text and (synchronised lyrics) the
/// time it starts at. Replaced as a whole when the track changes.
class LyricsModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role {
        /// The text of the line; empty for a gap (string).
        TextRole = Qt::UserRole + 1,
        /// When the line starts, in milliseconds; -1 in plain lyrics (number).
        TimeRole,
    };
    Q_ENUM(Role)

    explicit LyricsModel(QObject* parent = nullptr) : QAbstractListModel(parent) {}

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setLines(QList<lyrics::Line> lines);
    [[nodiscard]] const lyrics::Line* line(int row) const;

private:
    QList<lyrics::Line> m_lines;
};

/// The lyrics of the loaded track, for the Lyrics module (singleton `Lyrics`, module `Pulse.Ui`).
///
/// It follows the player: when the loaded track changes its lyrics are looked for (`findLyrics`: an
/// `.lrc` file next to the audio file, the tags, a `.txt` file) on a thread of its own, and put in
/// `model`. Nothing is read until a view says it is looking (`enabled`: the module is shown): a
/// hidden module costs nothing. While the lyrics are synchronised `activeLine` follows the player's
/// position — the line being sung, -1 before the first — and `seekToLine` jumps to a line.
///
/// **Online lookup (phase 9.3).** When `onlineEnabled` is on (the user's choice, off by default), a
/// track that has no lyrics of its own is looked up on LRCLIB by its title, artist and length,
/// after `kOnlineDelayMs` without the track changing (skipping through a list asks nothing). What
/// was found, or not found, is kept in the `OnlineCache`: a track is asked about once. Local lyrics
/// always win and are looked for first; nothing is sent while `onlineEnabled` is off, whatever the
/// module shows. `onlineState` says where that stands.
///
/// Like `PlayerController`, it is created by the application and handed to QML through `create`.
class LyricsController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Lyrics)
    QML_SINGLETON

    /// A view is showing the lyrics: they are looked for. Off, nothing is read.
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// The lyrics of a track are being looked for.
    Q_PROPERTY(bool loading READ loading NOTIFY lyricsChanged)
    /// The loaded track has lyrics (`model` lists them).
    Q_PROPERTY(bool found READ found NOTIFY lyricsChanged)
    /// The lines carry the time they start at: `activeLine` and `seekToLine` mean something.
    Q_PROPERTY(bool synced READ synced NOTIFY lyricsChanged)
    /// Where the lyrics came from: "lrc" (an .lrc file), "tag-synced" (an ID3v2 SYLT frame), "tag"
    /// (the text field of the tags), "txt" (a .txt file), "online" (fetched, see below); empty when
    /// there are none.
    Q_PROPERTY(QString source READ source NOTIFY lyricsChanged)
    /// Row of the line being sung; -1 before the first line, in plain lyrics and when there are
    /// none.
    Q_PROPERTY(int activeLine READ activeLine NOTIFY activeLineChanged)
    Q_PROPERTY(int count READ count NOTIFY lyricsChanged)
    /// Lyrics may be looked up online for a track that has none (the user's choice; off by
    /// default).
    Q_PROPERTY(
        bool onlineEnabled READ onlineEnabled WRITE setOnlineEnabled NOTIFY onlineEnabledChanged)
    /// What became of the online lookup of the loaded track: "" (not asked: it is off, or local
    /// lyrics were found), "searching", "notfound" (the service has none), "failed" (it could not
    /// be reached), "untagged" (the track has no title or artist tag to ask with).
    Q_PROPERTY(QString onlineState READ onlineState NOTIFY lyricsChanged)
    Q_PROPERTY(QAbstractItemModel* model READ model CONSTANT)

public:
    explicit LyricsController(PlayerController& player, QObject* parent = nullptr);
    ~LyricsController() override;

    /// How long the loaded track must stay loaded before it is looked up online.
    static constexpr int kOnlineDelayMs = 800;

    /// The service the lookup goes through and the cache of its answers; the controller owns
    /// neither. Without them (the default) nothing is ever looked up online.
    void setOnlineService(online::OnlineClient* client, const online::OnlineCache* cache);

    /// Singleton factory used by the QML engine: returns the application instance.
    static LyricsController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    [[nodiscard]] bool loading() const { return m_loading; }
    [[nodiscard]] bool found() const { return !m_lyrics.isEmpty(); }
    [[nodiscard]] bool synced() const { return m_lyrics.synced; }
    [[nodiscard]] QString source() const;
    [[nodiscard]] int activeLine() const { return m_activeLine; }
    [[nodiscard]] int count() const { return static_cast<int>(m_lyrics.lines.size()); }
    [[nodiscard]] QAbstractItemModel* model() { return &m_model; }
    /// For the tests: how long a track must stay loaded before it is looked up online.
    void setOnlineDelayMs(int ms) { m_onlineTimer.setInterval(ms); }
    [[nodiscard]] bool onlineEnabled() const { return m_onlineEnabled; }
    void setOnlineEnabled(bool enabled);
    [[nodiscard]] QString onlineState() const;

    /// Plays from the start of line @p row (synchronised lyrics only; anything else does nothing).
    Q_INVOKABLE void seekToLine(int row);
    /// Reads the lyrics of the loaded track again (the files next to it may have changed).
    Q_INVOKABLE void reload();

signals:
    void enabledChanged();
    void onlineEnabledChanged();
    /// The lyrics (or whether they are being looked for) changed.
    void lyricsChanged();
    void activeLineChanged();

private:
    void onMediaChanged();
    void onPositionChanged();
    /// Starts looking for the lyrics of the loaded track when a view wants them and they are not
    /// there yet.
    void lookUp();
    void clear();
    /// What the thread found: the local lyrics, or (none, online on) what the cache says.
    struct Found {
        lyrics::Lyrics lyrics;
        online::OnlineCache::State cache = online::OnlineCache::State::Miss;
    };
    void adopt(quint64 generation, const QString& path, Found found);
    void searchOnline();
    void onOnlineReady(quint64 id, const online::LyricsResult& result);
    void cancelOnline();
    [[nodiscard]] bool onlineWanted() const;
    void updateActiveLine();

    PlayerController& m_player;
    LyricsModel m_model;
    lyrics::Lyrics m_lyrics;
    bool m_enabled = false;
    bool m_loading = false;
    int m_activeLine = -1;
    online::OnlineClient* m_client = nullptr;
    const online::OnlineCache* m_cache = nullptr;
    bool m_onlineEnabled = false;
    enum class OnlineState { Off, Searching, NotFound, Failed, Untagged };
    OnlineState m_onlineState = OnlineState::Off;
    online::TrackQuery m_query; ///< of the track being looked up (read where the player is)
    QTimer m_onlineTimer;
    quint64 m_onlineRequest = 0; ///< the client's number for the request in flight; 0: none
    // The file whose lyrics `m_lyrics` holds (or that is being looked up), and which answer is
    // current.
    QString m_path;
    quint64 m_generation = 0;
    // Last member: its jobs end before anything they post to goes away.
    QThreadPool m_pool;
};

} // namespace pulse::ui
