#include "ui/WindowMemory.h"

#include "settings/WindowPlacement.h"
#include "ui/WindowScreens.h"

#include <QGuiApplication>
#include <QJSEngine>
#include <QList>
#include <QPoint>
#include <QQmlEngine>
#include <QScreen>

namespace pulse::ui {

namespace {

WindowMemory* g_instance = nullptr;

} // namespace

WindowMemory::WindowMemory(settings::Settings& settings, QObject* parent)
    : QObject(parent), m_settings(settings), m_mode(settings.layoutMode()),
      m_positioning(platformPlacesWindows()) {
    m_timer.setSingleShot(true);
    m_timer.setInterval(kSaveDelayMs);
    connect(&m_timer, &QTimer::timeout, this, &WindowMemory::save);
    // A change made in the last fraction of a second must not be lost when the user quits.
    connect(qApp, &QCoreApplication::aboutToQuit, this, &WindowMemory::flush);
    if (g_instance == nullptr) {
        g_instance = this;
    }
}

WindowMemory::~WindowMemory() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

WindowMemory* WindowMemory::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

QWindow* WindowMemory::window() const {
    return m_window;
}

void WindowMemory::setWindow(QWindow* window) {
    if (window == m_window) {
        return;
    }
    if (m_window != nullptr) {
        m_window->disconnect(this);
    }
    m_timer.stop();
    m_following = false;
    m_window = window;
    if (m_window != nullptr) {
        connect(m_window, &QWindow::xChanged, this, &WindowMemory::scheduleSave);
        connect(m_window, &QWindow::yChanged, this, &WindowMemory::scheduleSave);
        connect(m_window, &QWindow::widthChanged, this, &WindowMemory::scheduleSave);
        connect(m_window, &QWindow::heightChanged, this, &WindowMemory::scheduleSave);
        connect(m_window, &QWindow::screenChanged, this, &WindowMemory::scheduleSave);
    }
    emit windowChanged();
}

QString WindowMemory::mode() const {
    return m_mode;
}

void WindowMemory::setMode(const QString& mode) {
    if (mode == m_mode) {
        return;
    }
    flush(); // a pending write belongs to the mode the window was in
    m_mode = mode;
    emit modeChanged();
}

bool WindowMemory::positioning() const {
    return m_positioning;
}

void WindowMemory::setPositioning(bool positioning) {
    if (positioning == m_positioning) {
        return;
    }
    m_positioning = positioning;
    emit positioningChanged();
}

bool WindowMemory::isPlain() const {
    return m_window != nullptr && m_window->isVisible() &&
           m_window->visibility() == QWindow::Windowed;
}

void WindowMemory::scheduleSave() {
    if (m_following) {
        m_timer.start();
    }
}

void WindowMemory::restore(QSize defaultSize) {
    if (m_window == nullptr) {
        return;
    }
    m_timer.stop();
    m_following = false;

    const settings::ResolvedPlacement placed =
        settings::resolvePlacement(m_settings.windowPlacement(m_mode), currentScreens(),
                                   defaultSize, m_window->minimumSize(), m_window->maximumSize());
    m_window->resize(placed.size);
    if (m_positioning && placed.position) {
        m_window->setPosition(*placed.position);
    }
    m_following = true;
}

void WindowMemory::save() {
    m_timer.stop();
    if (m_window == nullptr || !isPlain()) {
        return;
    }
    const settings::WindowPlacement placement = placementOf(*m_window, m_positioning);
    m_settings.setWindowPlacement(m_mode, placement);
}

void WindowMemory::flush() {
    if (m_timer.isActive()) {
        save();
    }
}

void WindowMemory::pause() {
    if (m_following) {
        save();
    }
    m_following = false;
    m_timer.stop();
}

} // namespace pulse::ui
