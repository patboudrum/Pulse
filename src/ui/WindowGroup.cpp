#include "ui/WindowGroup.h"

#include "settings/WindowPlacement.h"
#include "settings/WindowSnap.h"
#include "ui/WindowScreens.h"

#include <QCursor>
#include <QGuiApplication>
#include <QJSEngine>
#include <QQmlEngine>
#include <QScreen>

#include <algorithm>

namespace pulse::ui {

namespace {

WindowGroup* g_instance = nullptr;

QRect rectOf(const QWindow* window) {
    return QRect(window->position(), window->size());
}

} // namespace

WindowGroup::WindowGroup(settings::Settings& settings, QObject* parent)
    : QObject(parent), m_settings(settings), m_positioning(platformPlacesWindows()) {
    m_timer.setSingleShot(true);
    m_timer.setInterval(kSaveDelayMs);
    connect(&m_timer, &QTimer::timeout, this, &WindowGroup::flush);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &WindowGroup::flush);
    if (g_instance == nullptr) {
        g_instance = this;
    }
}

WindowGroup::~WindowGroup() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

WindowGroup* WindowGroup::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

bool WindowGroup::moving() const {
    return m_moving;
}

bool WindowGroup::positioning() const {
    return m_positioning;
}

void WindowGroup::setPositioning(bool positioning) {
    if (positioning == m_positioning) {
        return;
    }
    m_positioning = positioning;
    emit positioningChanged();
}

bool WindowGroup::isPlain(const QWindow* window) {
    return window != nullptr && window->isVisible() && window->visibility() == QWindow::Windowed;
}

bool WindowGroup::isRemembered(const QString& id) {
    return settings::Settings::defaultModuleOrder().contains(id);
}

void WindowGroup::add(const QString& id, QWindow* window) {
    if (window == nullptr) {
        return;
    }
    remove(id);
    m_entries.insert(id, Entry{window, false});
    const auto onChange = [this, id] { changed(id); };
    connect(window, &QWindow::xChanged, this, onChange);
    connect(window, &QWindow::yChanged, this, onChange);
    connect(window, &QWindow::widthChanged, this, onChange);
    connect(window, &QWindow::heightChanged, this, onChange);
    connect(window, &QWindow::screenChanged, this, onChange);
}

void WindowGroup::remove(const QString& id) {
    const auto found = m_entries.find(id);
    if (found == m_entries.end()) {
        return;
    }
    if (m_moving && m_move.id == id) {
        endMove();
    }
    if (m_dirty.contains(id)) {
        save(id);
    }
    if (found->window != nullptr) {
        found->window->disconnect(this);
    }
    m_entries.erase(found);
}

void WindowGroup::changed(const QString& id) {
    const auto found = m_entries.constFind(id);
    if (found != m_entries.constEnd() && found->following && isRemembered(id)) {
        m_dirty.insert(id);
        m_timer.start();
    }
}

void WindowGroup::restore(const QString& id, QSize defaultSize, QPoint defaultPosition) {
    const auto found = m_entries.find(id);
    if (found == m_entries.end() || found->window == nullptr) {
        return;
    }
    QWindow* window = found->window;
    found->following = false;
    m_dirty.remove(id);

    settings::WindowPlacement saved =
        isRemembered(id) ? m_settings.windowPlacement(id) : settings::WindowPlacement{};
    if (!saved.offset && m_positioning) {
        // Never placed: where the caller says, kept with its screen like any other placement.
        const QScreen* screen = QGuiApplication::screenAt(defaultPosition);
        if (screen == nullptr) {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen != nullptr) {
            saved.screen = screen->name();
            saved.offset = defaultPosition - screen->geometry().topLeft();
        }
    }
    const settings::ResolvedPlacement placed = settings::resolvePlacement(
        saved, currentScreens(), defaultSize, window->minimumSize(), window->maximumSize());
    window->resize(placed.size);
    if (m_positioning && placed.position) {
        window->setPosition(*placed.position);
    }
    found->following = true;
}

void WindowGroup::save(const QString& id) {
    m_dirty.remove(id);
    const auto found = m_entries.constFind(id);
    if (found == m_entries.constEnd() || !isRemembered(id) || !isPlain(found->window)) {
        return;
    }
    m_settings.setWindowPlacement(id, placementOf(*found->window, m_positioning));
}

void WindowGroup::flush() {
    m_timer.stop();
    const QSet<QString> pending = m_dirty;
    for (const QString& id : pending) {
        save(id);
    }
}

QStringList WindowGroup::liveIds() const {
    QStringList ids;
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
        if (isPlain(it->window)) {
            ids.append(it.key());
        }
    }
    ids.sort(); // the same order every time
    return ids;
}

QStringList WindowGroup::dockedWith(const QString& id) const {
    const QStringList ids = liveIds();
    const int start = static_cast<int>(ids.indexOf(id));
    QList<QRect> rects;
    for (const QString& live : ids) {
        rects.append(rectOf(m_entries.value(live).window));
    }
    QStringList result;
    for (const int index : settings::dockedGroup(rects, start)) {
        if (index != start) {
            result.append(ids.at(index));
        }
    }
    return result;
}

bool WindowGroup::beginMove(const QString& id, bool alone) {
    if (m_moving) {
        return false;
    }
    const QStringList ids = liveIds();
    const int start = static_cast<int>(ids.indexOf(id));
    if (start < 0) {
        return false;
    }
    QList<QRect> rects;
    for (const QString& live : ids) {
        rects.append(rectOf(m_entries.value(live).window));
    }
    const QList<int> members = alone ? QList<int>{start} : settings::dockedGroup(rects, start);

    Mover move;
    move.id = id;
    move.cursor = QCursor::pos();
    for (int i = 0; i < ids.size(); ++i) {
        if (members.contains(i)) {
            move.windows.append(m_entries.value(ids.at(i)).window);
            move.start.append(rects.at(i));
        } else {
            move.others.append(rects.at(i));
        }
    }
    for (const settings::ScreenArea& screen : currentScreens()) {
        if (screen.geometry.isValid()) {
            move.screens.append(screen.available.isValid() ? screen.available : screen.geometry);
        }
    }
    m_move = std::move(move);
    m_moving = true;
    emit movingChanged();
    return true;
}

void WindowGroup::updateMove() {
    moveTo(QCursor::pos());
}

void WindowGroup::moveTo(QPoint cursor) {
    if (!m_moving) {
        return;
    }
    const QPoint delta = cursor - m_move.cursor;
    QList<QRect> wanted;
    wanted.reserve(m_move.start.size());
    for (const QRect& rect : std::as_const(m_move.start)) {
        wanted.append(rect.translated(delta));
    }
    const QPoint snap = settings::snapOffset(wanted, m_move.others, m_move.screens);
    for (qsizetype i = 0; i < m_move.windows.size(); ++i) {
        if (m_move.windows.at(i) != nullptr) {
            m_move.windows.at(i)->setPosition(m_move.start.at(i).topLeft() + delta + snap);
        }
    }
}

bool WindowGroup::nudge(const QString& id, int dx, int dy, bool alone) {
    if (!beginMove(id, alone)) {
        return false;
    }
    const QPoint delta(dx, dy);
    // The window the step is asked for must stay where a pointer can still reach it.
    bool reachable = m_move.screens.isEmpty();
    const QWindow* lead = m_entries.value(id).window;
    const QRect leadRect = rectOf(lead).translated(delta);
    // The title strip (its top 24 px) has to touch a screen.
    const QRect strip(leadRect.topLeft(), QSize(leadRect.width(), qMin(24, leadRect.height())));
    for (const QRect& screen : std::as_const(m_move.screens)) {
        if (screen.intersects(strip)) {
            reachable = true;
        }
    }
    bool moved = false;
    if (reachable) {
        for (qsizetype i = 0; i < m_move.windows.size(); ++i) {
            if (m_move.windows.at(i) != nullptr) {
                m_move.windows.at(i)->setPosition(m_move.start.at(i).topLeft() + delta);
                moved = true;
            }
        }
    }
    endMove();
    return moved;
}

void WindowGroup::endMove() {
    if (!m_moving) {
        return;
    }
    m_moving = false;
    m_move = {};
    emit movingChanged();
}

} // namespace pulse::ui
