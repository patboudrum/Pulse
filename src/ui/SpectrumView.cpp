#include "ui/SpectrumView.h"

#include "ui/SpectrumProvider.h"

#include <QQuickWindow>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>

#include <algorithm>
#include <cstring>
#include <vector>

namespace pulse::ui {

namespace {

/// Thickness of the oscilloscope trace, in pixels.
constexpr double kScopeThickness = 1.5;

/// Frame period of a falling cap when the analysis is not running (60 Hz).
constexpr int kCapFrameMs = 16;

std::vector<double> toVector(const QList<qreal>& list) {
    return std::vector<double>(list.cbegin(), list.cend());
}

} // namespace

SpectrumView::SpectrumView(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    m_capTimer.setSingleShot(true);
    m_capTimer.setInterval(kCapFrameMs);
    connect(&m_capTimer, &QTimer::timeout, this, &SpectrumView::refresh);
}

void SpectrumView::refresh() {
    update();
}

void SpectrumView::setMode(Mode mode) {
    if (mode == m_mode) {
        return;
    }
    m_mode = mode;
    m_peaks.reset(); // bars start from rest when they come back
    emit modeChanged();
    refresh();
}

void SpectrumView::setSource(SpectrumProvider* source) {
    if (source == m_source) {
        return;
    }
    if (m_source != nullptr) {
        disconnect(m_source, nullptr, this, nullptr);
    }
    m_source = source;
    if (m_source != nullptr) {
        // A new frame: just ask for a repaint; the data is read when painting.
        connect(m_source, &SpectrumProvider::frameChanged, this, &SpectrumView::refresh);
        // The analysis stopping hands the caps over to their own timer: paint once more.
        connect(m_source, &SpectrumProvider::runningChanged, this, &SpectrumView::refresh);
    }
    emit sourceChanged();
    refresh();
}

void SpectrumView::setBands(const QList<qreal>& bands) {
    if (bands == m_bands) {
        return;
    }
    m_bands = bands;
    emit bandsChanged();
    if (m_mode == Bars) {
        refresh();
    }
}

void SpectrumView::setWaveform(const QList<qreal>& waveform) {
    if (waveform == m_waveform) {
        return;
    }
    m_waveform = waveform;
    emit waveformChanged();
    if (m_mode == Scope) {
        refresh();
    }
}

void SpectrumView::setStartColor(const QColor& color) {
    if (color == m_startColor) {
        return;
    }
    m_startColor = color;
    emit startColorChanged();
    refresh();
}

void SpectrumView::setEndColor(const QColor& color) {
    if (color == m_endColor) {
        return;
    }
    m_endColor = color;
    emit endColorChanged();
    refresh();
}

void SpectrumView::setPeakColor(const QColor& color) {
    if (color == m_peakColor) {
        return;
    }
    m_peakColor = color;
    emit peakColorChanged();
    refresh();
}

void SpectrumView::setPeakHold(bool enabled) {
    if (enabled == m_peakHold) {
        return;
    }
    m_peakHold = enabled;
    m_peaks.reset();
    emit peakHoldChanged();
    refresh();
}

void SpectrumView::setBarGap(qreal gap) {
    gap = std::clamp(gap, 0.0, 16.0);
    if (qFuzzyCompare(gap + 1.0, m_barGap + 1.0)) {
        return;
    }
    m_barGap = gap;
    emit barGapChanged();
    refresh();
}

void SpectrumView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        refresh();
    }
}

void SpectrumView::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    // Moved to another screen: the bars are aligned to the new device pixels.
    if (change == ItemDevicePixelRatioHasChanged) {
        refresh();
    }
}

QSGNode* SpectrumView::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    const double width = this->width();
    const double height = this->height();
    if (m_mode == Off || width <= 0.0 || height <= 0.0) {
        delete node;
        m_frameClock.invalidate();
        return nullptr;
    }

    // Time since the previous paint, for the falling caps; the first paint after a pause has none.
    double seconds = 0.0;
    if (m_frameClock.isValid()) {
        seconds = static_cast<double>(m_frameClock.nsecsElapsed()) / 1e9;
    }
    m_frameClock.restart();

    m_mesh.clear();
    bool again = false;
    if (m_mode == Bars) {
        const std::vector<double> levels =
            toVector(m_source != nullptr ? m_source->bands() : m_bands);
        BarStyle style;
        style.start = m_startColor;
        style.end = m_endColor;
        style.peak = m_peakColor;
        style.gap = m_barGap;
        style.devicePixelRatio = window() != nullptr ? window()->effectiveDevicePixelRatio() : 1.0;
        std::span<const double> peaks;
        if (m_peakHold) {
            again = m_peaks.update(levels, seconds);
            peaks = m_peaks.peaks();
        }
        buildBars(m_mesh, levels, peaks, width, height, style);
    } else {
        const std::vector<double> samples =
            toVector(m_source != nullptr ? m_source->waveform() : m_waveform);
        const double dpr = window() != nullptr ? window()->effectiveDevicePixelRatio() : 1.0;
        buildScope(m_mesh, samples, width, height, kScopeThickness, m_startColor, m_endColor, dpr);
    }

    if (node == nullptr) {
        node = new QSGGeometryNode;
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0, 0,
                                         QSGGeometry::UnsignedShortType);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
    }
    QSGGeometry* geometry = node->geometry();
    geometry->allocate(static_cast<int>(m_mesh.vertices.size()),
                       static_cast<int>(m_mesh.indices.size()));
    if (!m_mesh.empty()) {
        std::memcpy(geometry->vertexData(), m_mesh.vertices.data(),
                    m_mesh.vertices.size() * sizeof(ColoredVertex));
        std::memcpy(geometry->indexData(), m_mesh.indices.data(),
                    m_mesh.indices.size() * sizeof(std::uint16_t));
    }
    node->markDirty(QSGNode::DirtyGeometry);

    if (again && (m_source == nullptr || !m_source->running())) {
        // A cap is still falling and no analysis frame is coming to move it: draw the next one,
        // 16 ms from now rather than at once (a render loop on a fast screen would paint at its
        // refresh rate). While the analysis runs, its frames (≈ 60 Hz) already do this.
        m_capTimer.start();
    }
    return node;
}

} // namespace pulse::ui
