#include "ui/OnlineCoverController.h"

#include "cover/CoverStore.h"
#include "ui/OnlineTrack.h"
#include "ui/PlayerController.h"

#include <QJSEngine>
#include <QMetaObject>
#include <QUrl>

namespace pulse::ui {

namespace {

OnlineCoverController* g_instance = nullptr;

} // namespace

OnlineCoverController::OnlineCoverController(PlayerController& player, cover::CoverStore& store,
                                             QObject* parent)
    : QObject(parent), m_player(player), m_store(store) {
    g_instance = this;
    m_pool.setMaxThreadCount(1);
    m_timer.setSingleShot(true);
    m_timer.setInterval(kOnlineDelayMs);
    connect(&m_timer, &QTimer::timeout, this, &OnlineCoverController::searchOnline);
    connect(&m_player, &PlayerController::mediaChanged, this,
            &OnlineCoverController::onMediaChanged);
    m_path = m_player.hasMedia() ? m_player.source() : QString();
}

OnlineCoverController::~OnlineCoverController() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
    ++m_generation;
    cancelOnline();
    m_pool.waitForDone();
}

OnlineCoverController* OnlineCoverController::create(QQmlEngine* /*qmlEngine*/,
                                                     QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

void OnlineCoverController::setOnlineService(online::OnlineClient* client,
                                             const online::OnlineCache* cache) {
    if (m_client != nullptr) {
        cancelOnline();
        disconnect(m_client, nullptr, this, nullptr);
    }
    m_client = client;
    m_cache = cache;
    if (m_client != nullptr) {
        connect(m_client, &online::OnlineClient::coverReady, this,
                &OnlineCoverController::onOnlineReady);
    }
}

QString OnlineCoverController::state() const {
    switch (m_state) {
    case State::Searching:
        return QStringLiteral("searching");
    case State::NotFound:
        return QStringLiteral("notfound");
    case State::Failed:
        return QStringLiteral("failed");
    case State::Untagged:
        return QStringLiteral("untagged");
    case State::Off:
    case State::Looking:
        break;
    }
    return {};
}

bool OnlineCoverController::onlineWanted() const {
    return m_onlineEnabled && m_client != nullptr && m_cache != nullptr;
}

void OnlineCoverController::set(State state, const QString& url) {
    if (state == m_state && url == m_url) {
        return;
    }
    m_state = state;
    m_url = url;
    emit changed();
}

void OnlineCoverController::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    emit enabledChanged();
    if (m_enabled) {
        lookUp();
    } else if (m_state == State::Searching || m_state == State::Looking ||
               m_state == State::Failed) {
        // A hidden module asks nothing; the lookup starts again when it is shown (which also
        // tries again after a failure).
        ++m_generation;
        cancelOnline();
        set(State::Off, m_url);
    }
}

void OnlineCoverController::setOnlineEnabled(bool enabled) {
    if (enabled == m_onlineEnabled) {
        return;
    }
    m_onlineEnabled = enabled;
    emit onlineEnabledChanged();
    clear(); // off: what came from the network goes; on: the loaded track is looked up now
    lookUp();
}

void OnlineCoverController::onMediaChanged() {
    const QString path = m_player.hasMedia() ? m_player.source() : QString();
    if (path == m_path) {
        return;
    }
    m_path = path;
    clear();
    lookUp();
}

void OnlineCoverController::clear() {
    ++m_generation;
    cancelOnline();
    set(State::Off, QString());
}

void OnlineCoverController::cancelOnline() {
    m_timer.stop();
    if (m_request != 0 && m_client != nullptr) {
        m_client->cancel(m_request);
    }
    m_request = 0;
}

void OnlineCoverController::lookUp() {
    if (!m_enabled || !onlineWanted() || m_path.isEmpty() || m_state != State::Off ||
        !m_url.isEmpty()) {
        return;
    }
    m_state =
        State::Looking; // not shown (see `state()`): the track's own cover is being looked for
    const quint64 generation = ++m_generation;
    const QString path = m_path;
    m_query = onlineQueryOf(m_player);
    const online::TrackQuery query = m_query;
    const online::OnlineCache* cache = m_cache;
    cover::CoverStore* store = &m_store;
    m_pool.start([this, generation, path, query, cache, store] {
        Found found;
        found.hasOwnCover = !store->thumbnailFile(path).isEmpty();
        if (!found.hasOwnCover && online::canSearchCover(query)) {
            const online::OnlineCache::CoverEntry entry = cache->cover(query);
            found.cache = entry.state;
            if (entry.state == online::OnlineCache::State::Found) {
                found.path = store->pathOfThumbnail(entry.thumb);
                if (found.path.isEmpty()) {
                    found.cache = online::OnlineCache::State::Miss; // the thumbnail was trimmed
                }
            }
        }
        QMetaObject::invokeMethod(
            this, [this, generation, found] { adopt(generation, found); }, Qt::QueuedConnection);
    });
}

void OnlineCoverController::adopt(quint64 generation, const Found& found) {
    if (generation != m_generation) {
        return;
    }
    if (found.hasOwnCover) {
        set(State::Off, QString());
    } else if (!online::canSearchCover(m_query)) {
        set(State::Untagged, QString());
    } else if (found.cache == online::OnlineCache::State::Found) {
        set(State::Off, QUrl::fromLocalFile(found.path).toString());
    } else if (found.cache == online::OnlineCache::State::NotFound) {
        set(State::NotFound, QString());
    } else {
        set(State::Searching, QString());
        m_timer.start(); // not before the track has stayed: skipping through a list asks nothing
    }
}

void OnlineCoverController::searchOnline() {
    if (m_state != State::Searching || !onlineWanted() || m_request != 0) {
        return;
    }
    m_request = m_client->fetchCover(m_query);
}

void OnlineCoverController::onOnlineReady(quint64 id, const online::CoverResult& result) {
    if (id == 0 || id != m_request) {
        return;
    }
    m_request = 0;
    if (result.status != online::Status::Ok) {
        if (result.status == online::Status::NotFound && m_cache != nullptr) {
            m_cache->storeCover(m_query, QString());
        }
        set(result.status == online::Status::NotFound ? State::NotFound : State::Failed, QString());
        return;
    }
    // The picture is decoded and scaled off the UI thread, and may turn out to be unusable.
    const quint64 generation = m_generation;
    const QByteArray image = result.image;
    cover::CoverStore* store = &m_store;
    m_pool.start([this, generation, image, store] {
        const QString thumb = store->addPicture(image);
        QMetaObject::invokeMethod(
            this,
            [this, generation, thumb] {
                finish(generation, thumb,
                       thumb.isEmpty() ? online::Status::Failed : online::Status::Ok);
            },
            Qt::QueuedConnection);
    });
}

void OnlineCoverController::finish(quint64 generation, const QString& thumb,
                                   online::Status status) {
    if (generation != m_generation) {
        return;
    }
    if (status != online::Status::Ok) {
        set(State::Failed, QString()); // not kept: a picture that cannot be read is not "no cover"
        return;
    }
    if (m_cache != nullptr) {
        m_cache->storeCover(m_query, thumb);
    }
    const QString path = m_store.pathOfThumbnail(thumb);
    set(path.isEmpty() ? State::Failed : State::Off,
        path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString());
}

} // namespace pulse::ui
