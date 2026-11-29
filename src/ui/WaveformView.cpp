#include "ui/WaveformView.h"

#include <QSGFlatColorMaterial>
#include <QSGGeometry>
#include <QSGGeometryNode>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pulse::ui {

namespace {

constexpr int kMaxBars = 8000; // 4 vertices each: stays inside 16-bit indices

} // namespace

std::vector<WaveformBar> layoutWaveformBars(std::span<const double> peaks, double width,
                                            double height, double barWidth, double gap,
                                            double minHeight) {
    std::vector<WaveformBar> bars;
    if (peaks.empty() || width <= 0.0 || height <= 0.0 || barWidth <= 0.0) {
        return bars;
    }
    const double pitch = barWidth + std::max(0.0, gap);
    // The last bar needs no gap after it: n bars take n * pitch - gap.
    const auto fit = static_cast<std::size_t>(std::max(0.0, std::floor((width + gap) / pitch)));
    const std::size_t count = std::min({fit, peaks.size(), static_cast<std::size_t>(kMaxBars)});
    if (count == 0) {
        return bars;
    }
    bars.reserve(count);
    const std::size_t n = peaks.size();
    // The bars are spread over the whole width, not packed to the left.
    const double span = width - barWidth;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t first = i * n / count;
        const std::size_t last = std::max(first + 1, (i + 1) * n / count);
        double peak = 0.0;
        for (std::size_t p = first; p < last && p < n; ++p) {
            const double v = peaks[p];
            if (v > peak) { // NaN compares false: dropped
                peak = v;
            }
        }
        peak = std::clamp(peak, 0.0, 1.0);
        WaveformBar bar;
        bar.width = barWidth;
        bar.height = std::min(height, std::max(minHeight, peak * height));
        bar.x = count > 1 ? span * static_cast<double>(i) / static_cast<double>(count - 1) : 0.0;
        bar.y = (height - bar.height) / 2.0;
        bars.push_back(bar);
    }
    return bars;
}

WaveformView::WaveformView(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
}

void WaveformView::setPeaks(const QList<qreal>& peaks) {
    if (peaks == m_peaks) {
        return;
    }
    m_peaks = peaks;
    emit peaksChanged();
    update();
}

void WaveformView::setColor(const QColor& color) {
    if (color == m_color) {
        return;
    }
    m_color = color;
    emit colorChanged();
    update();
}

void WaveformView::setBarWidth(qreal width) {
    width = std::clamp(width, 1.0, 16.0);
    if (qFuzzyCompare(width, m_barWidth)) {
        return;
    }
    m_barWidth = width;
    emit barWidthChanged();
    update();
}

void WaveformView::setBarGap(qreal gap) {
    gap = std::clamp(gap, 0.0, 16.0);
    if (qFuzzyCompare(gap + 1.0, m_barGap + 1.0)) {
        return;
    }
    m_barGap = gap;
    emit barGapChanged();
    update();
}

void WaveformView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        update();
    }
}

QSGNode* WaveformView::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    const std::vector<double> peaks(m_peaks.cbegin(), m_peaks.cend());
    const std::vector<WaveformBar> bars =
        layoutWaveformBars(peaks, width(), height(), m_barWidth, m_barGap, 1.0);
    if (static_cast<int>(bars.size()) != m_barCount) {
        m_barCount = static_cast<int>(bars.size());
        emit barCountChanged();
    }
    if (bars.empty()) {
        delete node;
        return nullptr;
    }

    if (node == nullptr) {
        node = new QSGGeometryNode;
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 0, 0,
                                         QSGGeometry::UnsignedShortType);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGFlatColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
    }
    auto* material = static_cast<QSGFlatColorMaterial*>(node->material());
    material->setColor(m_color);
    node->markDirty(QSGNode::DirtyMaterial);

    QSGGeometry* geometry = node->geometry();
    geometry->allocate(static_cast<int>(bars.size()) * 4, static_cast<int>(bars.size()) * 6);
    auto* vertex = geometry->vertexDataAsPoint2D();
    auto* index = geometry->indexDataAsUShort();
    std::uint16_t base = 0;
    for (const WaveformBar& bar : bars) {
        const auto left = static_cast<float>(bar.x);
        const auto right = static_cast<float>(bar.x + bar.width);
        const auto top = static_cast<float>(bar.y);
        const auto bottom = static_cast<float>(bar.y + bar.height);
        vertex[0].set(left, top);
        vertex[1].set(right, top);
        vertex[2].set(right, bottom);
        vertex[3].set(left, bottom);
        vertex += 4;
        index[0] = base;
        index[1] = static_cast<std::uint16_t>(base + 1);
        index[2] = static_cast<std::uint16_t>(base + 2);
        index[3] = base;
        index[4] = static_cast<std::uint16_t>(base + 2);
        index[5] = static_cast<std::uint16_t>(base + 3);
        index += 6;
        base = static_cast<std::uint16_t>(base + 4);
    }
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

} // namespace pulse::ui
