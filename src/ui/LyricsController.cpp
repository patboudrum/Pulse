#include "ui/LyricsController.h"

#include "ui/OnlineTrack.h"
#include "ui/PlayerController.h"

#include <QJSEngine>
#include <QMetaObject>

#include <cmath>

namespace pulse::ui {

namespace {

LyricsController* g_instance = nullptr;

} // namespace

// ---- LyricsModel
// ----------------------------------------------------------------------------------------------

int LyricsModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_lines.size());
}

QVariant LyricsModel::data(const QModelIndex& index, int role) const {
    const lyrics::Line* line = this->line(index.row());
    if (!index.isValid() || line == nullptr) {
        return {};
    }
    switch (role) {
    case TextRole:
        return line->text;
    case TimeRole:
        return line->timeMs;
    default:
        return {};
    }
}

QHash<int, QByteArray> LyricsModel::roleNames() const {
    return {{TextRole, "text"}, {TimeRole, "timeMs"}};
}

void LyricsModel::setLines(QList<lyrics::Line> lines) {
    beginResetModel();
    m_lines = std::move(lines);
    endResetModel();
}

const lyrics::Line* LyricsModel::line(int row) const {
    return row >= 0 && row < m_lines.size() ? &m_lines.at(row) : nullptr;
}

// ---- LyricsController
// -----------------------------------------------------------------------------------------

LyricsController::LyricsController(PlayerController& player, QObject* parent)
    : QObject(parent), m_player(player) {
    g_instance = this;
    m_pool.setMaxThreadCount(1); // one track at a time; a newer request makes an older answer stale
    m_onlineTimer.setSingleShot(true);
    m_onlineTimer.setInterval(kOnlineDelayMs);
    connect(&m_onlineTimer, &QTimer::timeout, this, &LyricsController::searchOnline);
    connect(&m_player, &PlayerController::mediaChanged, this, &LyricsController::onMediaChanged);
    connect(&m_player, &PlayerController::positionChanged, this,
            &LyricsController::onPositionChanged);
    m_path = m_player.hasMedia() ? m_player.source() : QString();
}

LyricsController::~LyricsController() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
    // The job posts its answer to this object: wait for it before any member goes.
    ++m_generation;
    cancelOnline();
    m_pool.waitForDone();
}

LyricsController* LyricsController::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

QString LyricsController::source() const {
    switch (m_lyrics.source) {
    case lyrics::Source::LrcFile:
        return QStringLiteral("lrc");
    case lyrics::Source::TagSynced:
        return QStringLiteral("tag-synced");
    case lyrics::Source::TagText:
        return QStringLiteral("tag");
    case lyrics::Source::TextFile:
        return QStringLiteral("txt");
    case lyrics::Source::Online:
        return QStringLiteral("online");
    case lyrics::Source::None:
        break;
    }
    return {};
}

QString LyricsController::onlineState() const {
    switch (m_onlineState) {
    case OnlineState::Searching:
        return QStringLiteral("searching");
    case OnlineState::NotFound:
        return QStringLiteral("notfound");
    case OnlineState::Failed:
        return QStringLiteral("failed");
    case OnlineState::Untagged:
        return QStringLiteral("untagged");
    case OnlineState::Off:
        break;
    }
    return {};
}

void LyricsController::setOnlineService(online::OnlineClient* client,
                                        const online::OnlineCache* cache) {
    if (m_client != nullptr) {
        cancelOnline();
        disconnect(m_client, nullptr, this, nullptr);
    }
    m_client = client;
    m_cache = cache;
    if (m_client != nullptr) {
        connect(m_client, &online::OnlineClient::lyricsReady, this,
                &LyricsController::onOnlineReady);
    }
}

void LyricsController::setOnlineEnabled(bool enabled) {
    if (enabled == m_onlineEnabled) {
        return;
    }
    m_onlineEnabled = enabled;
    emit onlineEnabledChanged();
    // Off: what came from the network goes, and nothing more is asked. On: the loaded track is
    // looked up again, now with the service.
    clear();
    lookUp();
}

void LyricsController::cancelOnline() {
    m_onlineTimer.stop();
    if (m_onlineRequest != 0 && m_client != nullptr) {
        m_client->cancel(m_onlineRequest);
    }
    m_onlineRequest = 0;
}

void LyricsController::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    emit enabledChanged();
    if (m_enabled) {
        lookUp();
    } else if (m_onlineState == OnlineState::Searching) {
        // A hidden module asks nothing: the request is given up (it starts again when it is shown).
        cancelOnline();
        m_onlineState = OnlineState::Off;
        emit lyricsChanged();
    }
}

void LyricsController::onMediaChanged() {
    const QString path = m_player.hasMedia() ? m_player.source() : QString();
    if (path == m_path) {
        return; // the same file again (its tags were read, say): its lyrics are still the ones
    }
    m_path = path;
    clear();
    lookUp();
}

void LyricsController::onPositionChanged() {
    updateActiveLine();
}

void LyricsController::clear() {
    ++m_generation; // whatever is being looked up is for another track
    cancelOnline();
    const bool changed = m_loading || !m_lyrics.isEmpty() || m_onlineState != OnlineState::Off;
    m_onlineState = OnlineState::Off;
    m_loading = false;
    m_lyrics = {};
    m_model.setLines({});
    if (changed) {
        emit lyricsChanged();
    }
    updateActiveLine();
}

void LyricsController::reload() {
    clear();
    lookUp();
}

void LyricsController::lookUp() {
    if (!m_enabled || m_path.isEmpty() || m_loading || !m_lyrics.isEmpty() ||
        m_onlineState == OnlineState::Searching) {
        return;
    }
    m_loading = true;
    emit lyricsChanged();
    const quint64 generation = ++m_generation;
    const QString path = m_path;
    // What is asked online is read here, where the player is; the thread only reads files.
    const bool online = onlineWanted();
    m_query = onlineQueryOf(m_player);
    const online::TrackQuery query = m_query;
    const online::OnlineCache* cache = m_cache;
    m_pool.start([this, generation, path, online, query, cache] {
        Found found;
        found.lyrics = lyrics::findLyrics(path);
        if (found.lyrics.isEmpty() && online && online::canSearchLyrics(query)) {
            const online::OnlineCache::LyricsEntry entry = cache->lyrics(query);
            found.cache = entry.state;
            if (entry.state == online::OnlineCache::State::Found) {
                found.lyrics = entry.lyrics;
            }
        }
        QMetaObject::invokeMethod(
            this,
            [this, generation, path, found = std::move(found)]() mutable {
                adopt(generation, path, std::move(found));
            },
            Qt::QueuedConnection);
    });
}

void LyricsController::adopt(quint64 generation, const QString& path, Found found) {
    if (generation != m_generation || path != m_path) {
        return; // the track changed while the files were read
    }
    m_loading = false;
    m_lyrics = std::move(found.lyrics);
    m_model.setLines(m_lyrics.lines);
    m_onlineState = OnlineState::Off;
    if (m_lyrics.isEmpty() && onlineWanted()) {
        if (!online::canSearchLyrics(m_query)) {
            m_onlineState = OnlineState::Untagged;
        } else if (found.cache == online::OnlineCache::State::NotFound) {
            m_onlineState = OnlineState::NotFound;
        } else {
            // Not before the track has stayed: skipping through a list asks nothing.
            m_onlineState = OnlineState::Searching;
            m_onlineTimer.start();
        }
    }
    emit lyricsChanged();
    updateActiveLine();
}

void LyricsController::searchOnline() {
    if (m_onlineState != OnlineState::Searching || !onlineWanted() || m_onlineRequest != 0) {
        return;
    }
    m_onlineRequest = m_client->fetchLyrics(m_query);
}

void LyricsController::onOnlineReady(quint64 id, const online::LyricsResult& result) {
    if (id == 0 || id != m_onlineRequest) {
        return; // the answer to a request that was given up
    }
    m_onlineRequest = 0;
    if (m_cache != nullptr) {
        m_cache->storeLyrics(m_query, result);
    }
    switch (result.status) {
    case online::Status::Ok:
        m_lyrics = result.lyrics;
        m_model.setLines(m_lyrics.lines);
        m_onlineState = OnlineState::Off;
        break;
    case online::Status::NotFound:
        m_onlineState = OnlineState::NotFound;
        break;
    case online::Status::Failed:
        m_onlineState = OnlineState::Failed;
        break;
    }
    emit lyricsChanged();
    updateActiveLine();
}

bool LyricsController::onlineWanted() const {
    return m_onlineEnabled && m_client != nullptr && m_cache != nullptr;
}

void LyricsController::updateActiveLine() {
    const int line =
        m_lyrics.synced ? m_lyrics.lineAt(std::llround(m_player.position() * 1000.0)) : -1;
    if (line != m_activeLine) {
        m_activeLine = line;
        emit activeLineChanged();
    }
}

void LyricsController::seekToLine(int row) {
    const lyrics::Line* line = m_model.line(row);
    if (!m_lyrics.synced || line == nullptr) {
        return;
    }
    m_player.seek(static_cast<double>(line->timeMs) / 1000.0);
}

} // namespace pulse::ui
