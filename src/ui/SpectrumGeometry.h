#pragma once

#include <QColor>

#include <cstdint>
#include <span>
#include <vector>

namespace pulse::ui {

/// One vertex of a coloured 2D mesh. Same layout as `QSGGeometry::ColoredPoint2D` (the scene graph
/// geometry is filled with a plain copy); the colour is **premultiplied** by its alpha, as the
/// scene graph's vertex-colour material expects.
struct ColoredVertex {
    float x = 0.0F;
    float y = 0.0F;
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 0;
};
static_assert(sizeof(ColoredVertex) == 12, "must match QSGGeometry::ColoredPoint2D");

/// Triangles of a visualization, indexed. Vertex count is kept below 65 536 so that 16-bit indices
/// always suffice (`buildBars` and `buildScope` stop adding before that).
struct Mesh {
    std::vector<ColoredVertex> vertices;
    std::vector<std::uint16_t> indices;

    void clear() {
        vertices.clear();
        indices.clear();
    }
    [[nodiscard]] bool empty() const { return indices.empty(); }
};

/// Colour at height @p t (0 = bottom/start, 1 = top/end) of the gradient, `t` clamped to 0..1.
[[nodiscard]] QColor gradientColor(const QColor& start, const QColor& end, double t);

/// What the bars look like (everything in device-independent pixels).
struct BarStyle {
    QColor start;                  ///< colour at the bottom of the display
    QColor end;                    ///< colour at the top of the display
    QColor peak;                   ///< colour of the peak-hold caps
    double gap = 2.0;              ///< space between two bars
    double minHeight = 1.0;        ///< a silent bar is still drawn this high (a quiet baseline)
    double peakHeight = 2.0;       ///< thickness of a peak cap
    double devicePixelRatio = 1.0; ///< bars are aligned to whole device pixels
};

/// Falling peak markers, one per bar: a peak jumps up with its bar, stays put for a moment, then
/// falls with growing speed (like a dropped object) until it meets the bar again. Pure
/// computation; the caller supplies the elapsed time, so it is deterministic under test.
class PeakHold {
public:
    /// @param holdSeconds how long a peak stays where it was reached.
    /// @param gravity how fast the fall speeds up, in bar heights per second per second.
    explicit PeakHold(double holdSeconds = 0.4, double gravity = 3.0)
        : m_holdSeconds(holdSeconds), m_gravity(gravity) {}

    /// Advances by @p seconds with the bars now at @p levels (0..1). A change in the number of bars
    /// starts over. Returns true while some peak is still above its bar, i.e. while another frame
    /// is needed even if the bars themselves stop changing.
    bool update(std::span<const double> levels, double seconds);

    [[nodiscard]] std::span<const double> peaks() const { return m_peaks; }
    void reset();

private:
    double m_holdSeconds;
    double m_gravity;
    std::vector<double> m_peaks;
    std::vector<double> m_hold;  ///< seconds of hold left, per bar
    std::vector<double> m_speed; ///< current fall speed, per bar
};

/// Appends the bars (and, if @p peaks has the same length as @p levels, their caps) of a
/// @p width × @p height display to @p mesh. `levels` are 0..1 (out-of-range values are clamped),
/// left to right. The colour follows the *height* on the display, not the bar: a quiet bar is all
/// `start`, a loud one runs up to `end`.
void buildBars(Mesh& mesh, std::span<const double> levels, std::span<const double> peaks,
               double width, double height, const BarStyle& style);

/// Appends the oscilloscope trace of @p samples (-1..1, oldest first) as a ribbon of @p thickness
/// pixels. A trace with more samples than the display has pixels is reduced, keeping the loudest
/// sample of each group, so a spike is never lost. The colour goes from `start` on the centre line
/// to `end` at the extremes.
void buildScope(Mesh& mesh, std::span<const double> samples, double width, double height,
                double thickness, const QColor& start, const QColor& end,
                double devicePixelRatio = 1.0);

} // namespace pulse::ui
