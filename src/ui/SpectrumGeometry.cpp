#include "ui/SpectrumGeometry.h"

#include <algorithm>
#include <cmath>

namespace pulse::ui {

namespace {

constexpr std::size_t kMaxVertices = 65532; ///< stays addressable by 16-bit indices, in whole quads

double clamp01(double v) {
    if (std::isnan(v)) {
        return 0.0;
    }
    return std::clamp(v, 0.0, 1.0);
}

ColoredVertex vertex(double x, double y, const QColor& color) {
    // Premultiplied, 8 bits per channel.
    const double alpha = color.alphaF();
    const auto channel = [alpha](double c) {
        return static_cast<std::uint8_t>(std::lround(std::clamp(c * alpha, 0.0, 1.0) * 255.0));
    };
    ColoredVertex v;
    v.x = static_cast<float>(x);
    v.y = static_cast<float>(y);
    v.r = channel(color.redF());
    v.g = channel(color.greenF());
    v.b = channel(color.blueF());
    v.a = static_cast<std::uint8_t>(std::lround(std::clamp(alpha, 0.0, 1.0) * 255.0));
    return v;
}

/// Adds the quad (x0,y0)-(x1,y1) whose top corners have colour @p top and bottom corners @p bottom.
/// Returns false (adding nothing) when the mesh is full.
bool addQuad(Mesh& mesh, double x0, double y0, double x1, double y1, const QColor& top,
             const QColor& bottom) {
    if (mesh.vertices.size() + 4 > kMaxVertices) {
        return false;
    }
    const auto base = static_cast<std::uint16_t>(mesh.vertices.size());
    mesh.vertices.push_back(vertex(x0, y0, top));
    mesh.vertices.push_back(vertex(x1, y0, top));
    mesh.vertices.push_back(vertex(x0, y1, bottom));
    mesh.vertices.push_back(vertex(x1, y1, bottom));
    for (const std::uint16_t offset : {0, 1, 2, 1, 3, 2}) {
        mesh.indices.push_back(static_cast<std::uint16_t>(base + offset));
    }
    return true;
}

} // namespace

QColor gradientColor(const QColor& start, const QColor& end, double t) {
    t = clamp01(t);
    const auto mix = [t](double a, double b) { return a + (b - a) * t; };
    QColor out;
    out.setRgbF(static_cast<float>(mix(start.redF(), end.redF())),
                static_cast<float>(mix(start.greenF(), end.greenF())),
                static_cast<float>(mix(start.blueF(), end.blueF())),
                static_cast<float>(mix(start.alphaF(), end.alphaF())));
    return out;
}

bool PeakHold::update(std::span<const double> levels, double seconds) {
    if (!(seconds > 0.0)) {
        seconds = 0.0; // negative, NaN: no time passed
    }
    seconds = std::min(seconds, 0.25); // a stalled frame must not make the peaks jump
    if (levels.size() != m_peaks.size()) {
        m_peaks.assign(levels.size(), 0.0);
        m_hold.assign(levels.size(), 0.0);
        m_speed.assign(levels.size(), 0.0);
    }
    bool above = false;
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const double level = clamp01(levels[i]);
        if (level >= m_peaks[i]) {
            m_peaks[i] = level;
            m_hold[i] = m_holdSeconds;
            m_speed[i] = 0.0;
            continue;
        }
        if (m_hold[i] > 0.0) {
            m_hold[i] = std::max(0.0, m_hold[i] - seconds);
        } else {
            m_speed[i] += m_gravity * seconds;
            m_peaks[i] = std::max(level, m_peaks[i] - m_speed[i] * seconds);
        }
        above = above || m_peaks[i] > level;
    }
    return above;
}

void PeakHold::reset() {
    m_peaks.clear();
    m_hold.clear();
    m_speed.clear();
}

void buildBars(Mesh& mesh, std::span<const double> levels, std::span<const double> peaks,
               double width, double height, const BarStyle& style) {
    const std::size_t count = levels.size();
    if (count == 0 || !(width > 0.0) || !(height > 0.0)) {
        return;
    }
    const double dpr = style.devicePixelRatio > 0.0 ? style.devicePixelRatio : 1.0;
    const bool withPeaks = peaks.size() == count;
    // Edges are rounded to whole device pixels so that bars keep a constant width and a crisp edge
    // while they move; the gap is taken off the right side of each slot.
    const double slot = (width + style.gap) / static_cast<double>(count);
    const double gap = std::min(style.gap, slot * 0.5);
    const auto edge = [&](std::size_t i) {
        return std::round(static_cast<double>(i) * slot * dpr) / dpr;
    };
    for (std::size_t i = 0; i < count; ++i) {
        const double x0 = edge(i);
        const double x1 = std::min(width, std::max(x0 + 1.0 / dpr, edge(i + 1) - gap));
        const double level = clamp01(levels[i]);
        const double barHeight = std::clamp(level * height, style.minHeight, height);
        const double top = height - barHeight;
        // The gradient is fixed to the display: this bar's top is the colour of its own height.
        const QColor topColor = gradientColor(style.start, style.end, barHeight / height);
        if (!addQuad(mesh, x0, top, x1, height, topColor, style.start)) {
            return;
        }
        if (withPeaks && peaks[i] > 0.0) {
            const double peakTop =
                std::max(0.0, height - clamp01(peaks[i]) * height - style.peakHeight);
            // Never sink into the bar: a cap sits on top of it.
            const double capBottom = std::min(peakTop + style.peakHeight, top);
            if (capBottom > peakTop &&
                !addQuad(mesh, x0, peakTop, x1, capBottom, style.peak, style.peak)) {
                return;
            }
        }
    }
}

void buildScope(Mesh& mesh, std::span<const double> samples, double width, double height,
                double thickness, const QColor& start, const QColor& end, double devicePixelRatio) {
    if (samples.size() < 2 || !(width > 0.0) || !(height > 0.0)) {
        return;
    }
    const double dpr = devicePixelRatio > 0.0 ? devicePixelRatio : 1.0;
    const double half = std::max(thickness, 1.0 / dpr) / 2.0;
    // One point per device pixel column is all the display can show.
    const std::size_t maxPoints =
        std::clamp<std::size_t>(static_cast<std::size_t>(width * dpr), 2, kMaxVertices / 2 - 1);
    const std::size_t points = std::min(samples.size(), maxPoints);

    const double centre = height / 2.0;
    const double reach = centre - half; // so that the ribbon never leaves the display
    if (reach <= 0.0) {
        return;
    }
    std::vector<double> ys(points);
    for (std::size_t p = 0; p < points; ++p) {
        // Samples [first, last) of this point; reduced to the loudest one when several share it.
        const std::size_t first = p * samples.size() / points;
        const std::size_t last = std::max(first + 1, (p + 1) * samples.size() / points);
        double value = 0.0;
        for (std::size_t s = first; s < last && s < samples.size(); ++s) {
            const double v = std::isnan(samples[s]) ? 0.0 : std::clamp(samples[s], -1.0, 1.0);
            if (std::abs(v) > std::abs(value)) {
                value = v;
            }
        }
        ys[p] = centre - value * reach;
    }

    const auto base = mesh.vertices.size();
    if (base + points * 2 > kMaxVertices) {
        return;
    }
    for (std::size_t p = 0; p < points; ++p) {
        const double x =
            points == 1 ? 0.0 : width * static_cast<double>(p) / static_cast<double>(points - 1);
        const QColor color = gradientColor(start, end, std::abs(ys[p] - centre) / reach);
        mesh.vertices.push_back(vertex(x, ys[p] - half, color));
        mesh.vertices.push_back(vertex(x, ys[p] + half, color));
    }
    for (std::size_t p = 0; p + 1 < points; ++p) {
        const auto a = static_cast<std::uint16_t>(base + p * 2);
        for (const std::uint16_t offset : {0, 1, 2, 1, 3, 2}) {
            mesh.indices.push_back(static_cast<std::uint16_t>(a + offset));
        }
    }
}

} // namespace pulse::ui
