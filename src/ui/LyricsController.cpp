#include "ui/LyricsController.h"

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
    case lyrics::Source::None:
        break;
    }
    return {};
}

void LyricsController::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    emit enabledChanged();
    if (m_enabled) {
        lookUp();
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
    const bool changed = m_loading || !m_lyrics.isEmpty();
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
    if (!m_enabled || m_path.isEmpty() || m_loading || !m_lyrics.isEmpty()) {
        return;
    }
    m_loading = true;
    emit lyricsChanged();
    const quint64 generation = ++m_generation;
    const QString path = m_path;
    m_pool.start([this, generation, path] {
        lyrics::Lyrics found = lyrics::findLyrics(path);
        QMetaObject::invokeMethod(
            this,
            [this, generation, path, found = std::move(found)]() mutable {
                adopt(generation, path, std::move(found));
            },
            Qt::QueuedConnection);
    });
}

void LyricsController::adopt(quint64 generation, const QString& path, lyrics::Lyrics found) {
    if (generation != m_generation || path != m_path) {
        return; // the track changed while the files were read
    }
    m_loading = false;
    m_lyrics = std::move(found);
    m_model.setLines(m_lyrics.lines);
    emit lyricsChanged();
    updateActiveLine();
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
