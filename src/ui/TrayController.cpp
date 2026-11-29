#include "ui/TrayController.h"

#include <QGuiApplication>
#include <QJSEngine>
#include <QQmlEngine>

namespace pulse::ui {

namespace {

TrayController* g_instance = nullptr;

} // namespace

TrayController::TrayController(QObject* parent) : QObject(parent) {
    // What the application was set to, put back when the controller goes (the tests make several).
    m_quitOnLastWindowClosedAtStart = QGuiApplication::quitOnLastWindowClosed();
    if (g_instance == nullptr) {
        g_instance = this;
    }
}

TrayController::~TrayController() {
    QGuiApplication::setQuitOnLastWindowClosed(m_quitOnLastWindowClosedAtStart);
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

TrayController* TrayController::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

bool TrayController::iconWanted() const {
    return m_iconWanted;
}

void TrayController::setIconWanted(bool wanted) {
    if (wanted == m_iconWanted) {
        return;
    }
    m_iconWanted = wanted;
    update();
}

bool TrayController::closeToTray() const {
    return m_closeToTray;
}

void TrayController::setCloseToTray(bool close) {
    if (close == m_closeToTray) {
        return;
    }
    m_closeToTray = close;
    update();
}

bool TrayController::available() const {
    return m_available;
}

void TrayController::setAvailable(bool available) {
    if (available == m_available) {
        return;
    }
    m_available = available;
    update();
}

bool TrayController::iconShown() const {
    return m_iconWanted && m_available;
}

bool TrayController::hideOnClose() const {
    return iconShown() && m_closeToTray && !m_sessionEnding;
}

bool TrayController::windowHidden() const {
    return m_windowHidden;
}

void TrayController::setSessionEnding() {
    m_sessionEnding = true;
    update();
}

bool TrayController::hideWindow() {
    if (!iconShown() || m_sessionEnding) {
        return false;
    }
    if (!m_windowHidden) {
        m_windowHidden = true;
        update();
        emit windowHiddenChanged();
    }
    return true;
}

void TrayController::showWindow() {
    if (m_windowHidden) {
        m_windowHidden = false;
        update();
        emit windowHiddenChanged();
    }
    emit showRequested();
}

void TrayController::toggleWindow() {
    if (m_windowHidden) {
        showWindow();
    } else {
        hideWindow();
    }
}

bool TrayController::closeRequested() {
    return hideOnClose() && hideWindow();
}

void TrayController::quit() {
    emit quitRequested();
}

void TrayController::update() {
    // The icon went (or never came) while the windows are away: nobody could bring them back.
    if (m_windowHidden && (!iconShown() || m_sessionEnding)) {
        m_windowHidden = false;
        emit windowHiddenChanged();
        emit showRequested();
    }
    // With the windows hidden, or about to be hidden by a close, "the last window closed" is not a
    // reason to quit. Otherwise the application keeps its usual behaviour.
    const bool keepAlive = m_windowHidden || hideOnClose();
    QGuiApplication::setQuitOnLastWindowClosed(keepAlive ? false : m_quitOnLastWindowClosedAtStart);
    emit changed();
}

} // namespace pulse::ui
