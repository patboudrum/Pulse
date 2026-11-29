#pragma once

#include "online/OnlineCache.h"
#include "online/OnlineClient.h"

#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QTimer>

#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace pulse::cover {
class CoverStore;
}

namespace pulse::ui {

class PlayerController;

/// The cover of the loaded track when it has none of its own and the user allowed looking it up
/// online (singleton `OnlineCover`, module `Pulse.Ui`, used by the Album Art module).
///
/// It follows the player. Nothing happens unless `onlineEnabled` (the user's choice, off by
/// default) and a view says it is looking (`enabled`: the Album Art module is shown). Then, for the
/// loaded track: its own cover (tags, `cover.jpg`…) is looked for first, on a thread of its own: if
/// there is one, nothing is asked. Else the answer kept in the `OnlineCache` is used; else, once
/// the track has stayed loaded `kOnlineDelayMs`, the album is looked up (MusicBrainz → Cover Art
/// Archive). The picture is stored as a thumbnail in the cover store (a decode, off the UI thread)
/// and offered as `url`. Only the Album Art module asks: the covers of lists and of the library are
/// never fetched, that would be a request per row.
///
/// Created by the application and handed to QML through `create`.
class OnlineCoverController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(OnlineCover)
    QML_SINGLETON

    /// A view is showing the cover: it may be looked up. Off, nothing is asked.
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// Covers may be looked up online (the user's choice; off by default).
    Q_PROPERTY(
        bool onlineEnabled READ onlineEnabled WRITE setOnlineEnabled NOTIFY onlineEnabledChanged)
    /// `file:` URL of the cover found online for the loaded track; empty when there is none (or the
    /// track has a cover of its own).
    Q_PROPERTY(QString url READ url NOTIFY changed)
    /// "" (nothing asked: off, or the track has its own cover), "searching", "notfound", "failed",
    /// "untagged" (no album or artist tag to ask with).
    Q_PROPERTY(QString state READ state NOTIFY changed)

public:
    static constexpr int kOnlineDelayMs = 800;

    /// @p store is where the covers live; it must outlive the controller.
    OnlineCoverController(PlayerController& player, cover::CoverStore& store,
                          QObject* parent = nullptr);
    ~OnlineCoverController() override;

    static OnlineCoverController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    /// The service and the cache of its answers; the controller owns neither. Without them nothing
    /// is ever looked up.
    void setOnlineService(online::OnlineClient* client, const online::OnlineCache* cache);

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    /// For the tests: how long a track must stay loaded before it is looked up online.
    void setOnlineDelayMs(int ms) { m_timer.setInterval(ms); }
    [[nodiscard]] bool onlineEnabled() const { return m_onlineEnabled; }
    void setOnlineEnabled(bool enabled);
    [[nodiscard]] QString url() const { return m_url; }
    [[nodiscard]] QString state() const;

signals:
    void enabledChanged();
    void onlineEnabledChanged();
    /// `url` or `state` changed.
    void changed();

private:
    enum class State { Off, Looking, Searching, NotFound, Failed, Untagged };
    /// What the thread found out about the loaded track.
    struct Found {
        bool hasOwnCover = false;
        online::OnlineCache::State cache = online::OnlineCache::State::Miss;
        QString
            path; ///< of the cached thumbnail, when `cache` is Found and the file is still there
    };

    void onMediaChanged();
    void clear();
    void lookUp();
    void adopt(quint64 generation, const Found& found);
    void searchOnline();
    void onOnlineReady(quint64 id, const online::CoverResult& result);
    void finish(quint64 generation, const QString& thumb, online::Status status);
    void cancelOnline();
    void set(State state, const QString& url);
    [[nodiscard]] bool onlineWanted() const;

    PlayerController& m_player;
    cover::CoverStore& m_store;
    online::OnlineClient* m_client = nullptr;
    const online::OnlineCache* m_cache = nullptr;
    bool m_enabled = false;
    bool m_onlineEnabled = false;
    State m_state = State::Off;
    QString m_url;
    QString m_path; ///< the loaded file
    online::TrackQuery m_query;
    QTimer m_timer;
    quint64 m_request = 0;
    quint64 m_generation = 0;
    // Last member: its jobs end before anything they post to goes away.
    QThreadPool m_pool;
};

} // namespace pulse::ui
