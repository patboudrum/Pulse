#pragma once

#include <QColor>
#include <QList>
#include <QQuickItem>

#include <QtQml/qqmlregistration.h>

#include <span>
#include <vector>

namespace pulse::ui {

/// One vertical bar of the waveform, in item coordinates: centred on the item's middle line.
struct WaveformBar {
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    bool operator==(const WaveformBar&) const = default;
};

/// Lays out the bars of a waveform of @p peaks (0..1, any number) for an item of @p width ×
/// @p height pixels: bars @p barWidth wide, @p gap apart, as many as fit (never more than there are
/// peaks, so a short track is not smeared; at most 8 000). Each bar shows the largest peak of the
/// slice of the track it stands for and is at least @p minHeight tall, so silence is still a line.
/// Pure geometry, so it can be tested without a window.
[[nodiscard]] std::vector<WaveformBar> layoutWaveformBars(std::span<const double> peaks,
                                                          double width, double height,
                                                          double barWidth, double gap,
                                                          double minHeight);

/// The picture of a track's loudness along its length (`WaveformView`, module `Pulse.Ui`): mirrored
/// vertical bars about the middle line, in one flat colour. It draws what it is given (`peaks`) and
/// nothing else — the Waveform Seeker puts two of them on top of each other, the played part in the
/// accent colour clipped to the position, which keeps the picture from being redrawn while the
/// track plays. One scene-graph node, rebuilt only when the data, the colour or the size change.
class WaveformView : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(WaveformView)

    /// Loudness along the track, 0..1, left to right.
    Q_PROPERTY(QList<qreal> peaks READ peaks WRITE setPeaks NOTIFY peaksChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    /// Width of a bar and the space between two, in pixels.
    Q_PROPERTY(qreal barWidth READ barWidth WRITE setBarWidth NOTIFY barWidthChanged)
    Q_PROPERTY(qreal barGap READ barGap WRITE setBarGap NOTIFY barGapChanged)
    /// How many bars are drawn now (for the tests).
    Q_PROPERTY(int barCount READ barCount NOTIFY barCountChanged)

public:
    explicit WaveformView(QQuickItem* parent = nullptr);

    [[nodiscard]] QList<qreal> peaks() const { return m_peaks; }
    [[nodiscard]] QColor color() const { return m_color; }
    [[nodiscard]] qreal barWidth() const { return m_barWidth; }
    [[nodiscard]] qreal barGap() const { return m_barGap; }
    [[nodiscard]] int barCount() const { return m_barCount; }

    void setPeaks(const QList<qreal>& peaks);
    void setColor(const QColor& color);
    void setBarWidth(qreal width);
    void setBarGap(qreal gap);

signals:
    void peaksChanged();
    void colorChanged();
    void barWidthChanged();
    void barGapChanged();
    void barCountChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    QList<qreal> m_peaks;
    QColor m_color = QColor(0x8b, 0x5c, 0xf6);
    qreal m_barWidth = 2.0;
    qreal m_barGap = 1.0;
    int m_barCount = 0;
};

} // namespace pulse::ui
