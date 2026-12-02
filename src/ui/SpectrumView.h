#pragma once

#include "ui/SpectrumGeometry.h"
#include "ui/SpectrumProvider.h" // QPointer needs the complete type

#include <QColor>
#include <QElapsedTimer>
#include <QList>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

#include <QtQml/qqmlregistration.h>

namespace pulse::ui {

/// The spectrum analyser / oscilloscope of the player display (`SpectrumView`, module `Pulse.Ui`).
///
/// Draws what it is given — `bands` (bar levels, 0..1) or `waveform` (-1..1) — and nothing else.
/// They come either from a `source` (the `Spectrum` feed: the view then reads the latest frame
/// itself when it paints, with no per-frame QML binding or list conversion in between) or, without
/// a source, from the `bands` / `waveform` properties, which is how it is tested with made-up
/// numbers. The picture is one scene-graph node with per-vertex colours: a gradient and ~100 bars
/// cost a single draw call and no texture, shader or off-screen pass, which keeps the "< 5 % CPU
/// with the spectrum on" budget.
///
/// Peak-hold caps fall by themselves, driven by the render loop's frame times; a frame is only
/// requested while data changes or a cap is still falling, so a view whose sound has stopped is
/// idle. While the analysis runs its frames drive the view; once it has stopped, a falling cap
/// asks for its own frames at 60 Hz at most (not at the screen's refresh rate: on a 120 Hz screen
/// that would double the cost of the fall for nothing).
class SpectrumView : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(SpectrumView)

    /// What is drawn.
    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)
    /// Where the data comes from (`Spectrum`). When set, `bands` / `waveform` are ignored.
    Q_PROPERTY(pulse::ui::SpectrumProvider* source READ source WRITE setSource NOTIFY sourceChanged)
    /// Bar levels, 0..1, left to right (used without a `source`).
    Q_PROPERTY(QList<qreal> bands READ bands WRITE setBands NOTIFY bandsChanged)
    /// Oscilloscope samples, -1..1, oldest first (used without a `source`).
    Q_PROPERTY(QList<qreal> waveform READ waveform WRITE setWaveform NOTIFY waveformChanged)
    /// Gradient, bottom → top (bars) or centre → extremes (oscilloscope): the skin's colours.
    Q_PROPERTY(QColor startColor READ startColor WRITE setStartColor NOTIFY startColorChanged)
    Q_PROPERTY(QColor endColor READ endColor WRITE setEndColor NOTIFY endColorChanged)
    /// Colour of the peak caps.
    Q_PROPERTY(QColor peakColor READ peakColor WRITE setPeakColor NOTIFY peakColorChanged)
    /// Draw the falling peak caps (bars only).
    Q_PROPERTY(bool peakHold READ peakHold WRITE setPeakHold NOTIFY peakHoldChanged)
    /// Space between two bars, in pixels.
    Q_PROPERTY(qreal barGap READ barGap WRITE setBarGap NOTIFY barGapChanged)

public:
    enum Mode {
        Bars,  ///< frequency bars
        Scope, ///< waveform
        Off,   ///< nothing is drawn
    };
    Q_ENUM(Mode)

    explicit SpectrumView(QQuickItem* parent = nullptr);

    [[nodiscard]] Mode mode() const { return m_mode; }
    [[nodiscard]] SpectrumProvider* source() const { return m_source; }
    [[nodiscard]] QList<qreal> bands() const { return m_bands; }
    [[nodiscard]] QList<qreal> waveform() const { return m_waveform; }
    [[nodiscard]] QColor startColor() const { return m_startColor; }
    [[nodiscard]] QColor endColor() const { return m_endColor; }
    [[nodiscard]] QColor peakColor() const { return m_peakColor; }
    [[nodiscard]] bool peakHold() const { return m_peakHold; }
    [[nodiscard]] qreal barGap() const { return m_barGap; }

    void setMode(Mode mode);
    void setSource(SpectrumProvider* source);
    void setBands(const QList<qreal>& bands);
    void setWaveform(const QList<qreal>& waveform);
    void setStartColor(const QColor& color);
    void setEndColor(const QColor& color);
    void setPeakColor(const QColor& color);
    void setPeakHold(bool enabled);
    void setBarGap(qreal gap);

signals:
    void modeChanged();
    void sourceChanged();
    void bandsChanged();
    void waveformChanged();
    void startColorChanged();
    void endColorChanged();
    void peakColorChanged();
    void peakHoldChanged();
    void barGapChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

private:
    /// Redraw on the next frame.
    void refresh();

    Mode m_mode = Bars;
    QPointer<SpectrumProvider> m_source;
    QList<qreal> m_bands;
    QList<qreal> m_waveform;
    QColor m_startColor = QColor(0x8b, 0x5c, 0xf6);
    QColor m_endColor = QColor(0x22, 0xd3, 0xee);
    QColor m_peakColor = QColor(255, 255, 255, 200);
    bool m_peakHold = true;
    qreal m_barGap = 2.0;

    PeakHold m_peaks;
    QTimer m_capTimer; ///< single shot: the next frame of a falling cap, when no analysis drives us
    QElapsedTimer m_frameClock; ///< time between two paints, for the peak caps
    Mesh m_mesh;                ///< reused between frames (no allocation once it has grown)
};

} // namespace pulse::ui
