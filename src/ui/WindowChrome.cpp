#include "ui/WindowChrome.h"

#include "platform/WindowEffectsFactory.h"

#include <QRect>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pulse::ui {

WindowChrome::WindowChrome(QObject* parent)
    : WindowChrome(platform::createWindowEffects(), parent) {}

WindowChrome::WindowChrome(std::unique_ptr<platform::IWindowEffects> effects, QObject* parent)
    : QObject(parent), m_effects(std::move(effects)) {}

WindowChrome::~WindowChrome() {
    // Leave the compositor in a clean state if we outlive the window.
    if (m_window != nullptr && m_blurActive) {
        m_effects->setBlurBehind(m_window, false, QRegion());
    }
}

QWindow* WindowChrome::window() const {
    return m_window;
}

void WindowChrome::setWindow(QWindow* window) {
    if (m_window == window) {
        return;
    }
    if (m_window != nullptr) {
        m_window->disconnect(this);
    }
    m_window = window;
    m_blurSupported = false;
    m_blurActive = false;
    if (m_window != nullptr) {
        // The native surface only exists once the window is visible, so (re)apply on show.
        connect(m_window, &QWindow::visibleChanged, this, [this] { apply(); });
        connect(m_window, &QWindow::visibilityChanged, this, [this] { apply(); });
        connect(m_window, &QWindow::widthChanged, this, [this] { apply(); });
        connect(m_window, &QWindow::heightChanged, this, [this] { apply(); });
    }
    emit windowChanged();
    apply();
}

bool WindowChrome::blurSupported() const {
    return m_blurSupported;
}

bool WindowChrome::blurActive() const {
    return m_blurActive;
}

bool WindowChrome::reduceTransparency() const {
    return m_reduceTransparency;
}

void WindowChrome::setReduceTransparency(bool reduce) {
    if (m_reduceTransparency == reduce) {
        return;
    }
    m_reduceTransparency = reduce;
    emit reduceTransparencyChanged();
    apply();
}

int WindowChrome::cornerRadius() const {
    return m_cornerRadius;
}

void WindowChrome::setCornerRadius(int radius) {
    radius = std::max(radius, 0);
    if (m_cornerRadius == radius) {
        return;
    }
    m_cornerRadius = radius;
    emit cornerRadiusChanged();
    apply();
}

QString WindowChrome::backendName() const {
    return m_effects->backendName();
}

bool WindowChrome::startMove() {
    return m_window != nullptr && m_window->startSystemMove();
}

bool WindowChrome::startResize(int edges) {
    return m_window != nullptr && m_window->startSystemResize(Qt::Edges::fromInt(edges));
}

void WindowChrome::refresh() {
    apply();
}

void WindowChrome::apply() {
    bool supported = false;
    bool active = false;

    if (m_window != nullptr && m_window->isVisible()) {
        supported = m_effects->isBlurAvailable();
        if (supported) {
            const bool wanted = !m_reduceTransparency;
            // Maximized / fullscreen windows have square corners.
            const bool square = m_window->visibility() == QWindow::Maximized ||
                                m_window->visibility() == QWindow::FullScreen;
            const QRegion region =
                wanted ? roundedRegion(m_window->size(), square ? 0 : m_cornerRadius) : QRegion();
            active = m_effects->setBlurBehind(m_window, wanted, region) && wanted;
        }
    }

    if (supported != m_blurSupported || active != m_blurActive) {
        m_blurSupported = supported;
        m_blurActive = active;
        emit stateChanged();
    }
}

QRegion WindowChrome::roundedRegion(QSize size, int radius) {
    const int width = size.width();
    const int height = size.height();
    radius = std::min(radius, std::min(width, height) / 2);
    if (radius <= 0) {
        return {QRect(0, 0, width, height)};
    }

    // Middle band, then one 1px strip per corner row, inset according to the circle equation.
    QRegion region(QRect(0, radius, width, height - (2 * radius)));
    for (int row = 0; row < radius; ++row) {
        const double dy = radius - row - 0.5;
        const double dx = std::sqrt((static_cast<double>(radius) * radius) - (dy * dy));
        const int inset = static_cast<int>(std::ceil(radius - dx));
        const int stripWidth = width - (2 * inset);
        region += QRect(inset, row, stripWidth, 1);
        region += QRect(inset, height - 1 - row, stripWidth, 1);
    }
    return region;
}

} // namespace pulse::ui
