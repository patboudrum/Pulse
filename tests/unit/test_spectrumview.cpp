// The drawing side of the spectrum (phase 3.4): the pure geometry (bars, gradient, peak caps,
// oscilloscope) and the scene-graph item, rendered for real with Qt's software backend.
#include "ui/SpectrumGeometry.h"
#include "ui/SpectrumView.h"

#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace pulse::ui;

namespace {

const QColor kStart(0, 0, 255);
const QColor kEnd(255, 0, 0);

BarStyle style() {
    BarStyle s;
    s.start = kStart;
    s.end = kEnd;
    s.peak = QColor(255, 255, 255);
    s.gap = 2.0;
    return s;
}

/// Smallest and largest y of the mesh.
std::pair<float, float> verticalExtent(const Mesh& mesh) {
    float lo = 1e9F;
    float hi = -1e9F;
    for (const ColoredVertex& v : mesh.vertices) {
        lo = std::min(lo, v.y);
        hi = std::max(hi, v.y);
    }
    return {lo, hi};
}

} // namespace

class TestSpectrumView : public QObject {
    Q_OBJECT

private slots:
    void gradientEndsAndClamping();
    void peakHoldRisesHoldsThenFalls();
    void peakHoldRestartsWhenBarCountChanges();
    void peakHoldIgnoresBadTime();
    void barsFillTheWidthWithoutOverlap();
    void barHeightsFollowTheLevels();
    void gradientFollowsHeightNotBar();
    void silentBarsKeepABaseline();
    void peakCapsSitAboveTheirBars();
    void hostileLevelsDoNotBreakBars();
    void manyBarsStayWithinSixteenBitIndices();
    void scopeStaysInsideTheDisplay();
    void scopeKeepsTheLoudestSampleWhenReduced();
    void scopeNeedsTwoSamples();
    void premultipliedColours();
    void itemDrawsBarsOnScreen();
    void itemDrawsNothingWhenOff();
};

void TestSpectrumView::gradientEndsAndClamping() {
    QCOMPARE(gradientColor(kStart, kEnd, 0.0), kStart);
    QCOMPARE(gradientColor(kStart, kEnd, 1.0), kEnd);
    QCOMPARE(gradientColor(kStart, kEnd, -3.0), kStart);
    QCOMPARE(gradientColor(kStart, kEnd, 9.0), kEnd);
    QCOMPARE(gradientColor(kStart, kEnd, std::nan("")), kStart);
    const QColor mid = gradientColor(kStart, kEnd, 0.5);
    QVERIFY(std::abs(mid.red() - 128) <= 1);
    QVERIFY(std::abs(mid.blue() - 128) <= 1);
}

void TestSpectrumView::peakHoldRisesHoldsThenFalls() {
    PeakHold hold(0.4, 3.0);
    std::vector<double> levels{0.8, 0.2};
    hold.update(levels, 0.016);
    QCOMPARE(hold.peaks()[0], 0.8); // a peak jumps up with its bar at once
    QCOMPARE(hold.peaks()[1], 0.2);

    levels = {0.1, 0.2};
    // The first bar drops: its peak stays for the hold time…
    for (int i = 0; i < 20; ++i) { // 0.32 s
        QVERIFY(hold.update(levels, 0.016));
    }
    QCOMPARE(hold.peaks()[0], 0.8);
    // …then falls, faster and faster, and ends on the bar's level.
    const double before = hold.peaks()[0];
    for (int i = 0; i < 10; ++i) {
        hold.update(levels, 0.016);
    }
    const double afterOne = hold.peaks()[0];
    QVERIFY(afterOne < before);
    for (int i = 0; i < 10; ++i) {
        hold.update(levels, 0.016);
    }
    QVERIFY(before - afterOne < afterOne - hold.peaks()[0] + 0.5); // still moving
    bool moving = true;
    for (int i = 0; i < 300 && moving; ++i) {
        moving = hold.update(levels, 0.016);
    }
    QVERIFY(!moving);
    QCOMPARE(hold.peaks()[0], 0.1); // never below the bar
    QCOMPARE(hold.peaks()[1], 0.2);

    // A new peak restarts the hold.
    levels = {0.5, 0.2};
    hold.update(levels, 0.016);
    QCOMPARE(hold.peaks()[0], 0.5);
}

void TestSpectrumView::peakHoldRestartsWhenBarCountChanges() {
    PeakHold hold;
    hold.update(std::vector<double>{0.9, 0.9, 0.9}, 0.016);
    hold.update(std::vector<double>{0.1, 0.1}, 0.016);
    QCOMPARE(hold.peaks().size(), std::size_t{2});
    QCOMPARE(hold.peaks()[0], 0.1);
    hold.reset();
    QVERIFY(hold.peaks().empty());
}

void TestSpectrumView::peakHoldIgnoresBadTime() {
    PeakHold hold(0.0, 3.0);
    hold.update(std::vector<double>{0.9}, 0.016);
    const std::vector<double> low{0.0};
    hold.update(low, -5.0);
    hold.update(low, std::nan(""));
    QCOMPARE(hold.peaks()[0], 0.9); // no time passed: nothing moved
    // A stalled frame (window hidden for an hour) must not drop the cap in one go.
    hold.update(low, 3600.0);
    QVERIFY(hold.peaks()[0] > 0.5);
}

void TestSpectrumView::barsFillTheWidthWithoutOverlap() {
    for (const int count : {1, 7, 32, 64, 100}) {
        for (const double dpr : {1.0, 1.5, 2.0}) {
            Mesh mesh;
            BarStyle s = style();
            s.devicePixelRatio = dpr;
            const std::vector<double> levels(static_cast<std::size_t>(count), 0.5);
            buildBars(mesh, levels, {}, 300.0, 40.0, s);
            QCOMPARE(mesh.vertices.size(), static_cast<std::size_t>(count) * 4);
            QCOMPARE(mesh.indices.size(), static_cast<std::size_t>(count) * 6);
            float previousRight = -1e9F;
            for (int i = 0; i < count; ++i) {
                const auto& topLeft = mesh.vertices[static_cast<std::size_t>(i) * 4];
                const auto& topRight = mesh.vertices[static_cast<std::size_t>(i) * 4 + 1];
                QVERIFY2(topRight.x > topLeft.x, "a bar has a positive width");
                QVERIFY2(topLeft.x >= previousRight, "bars do not overlap");
                QVERIFY(topRight.x <= 300.0F + 0.001F);
                previousRight = topRight.x;
            }
            QCOMPARE(mesh.vertices[0].x, 0.0F);
            QVERIFY2(previousRight > 300.0F - 2.0F * (1.0F / static_cast<float>(dpr)) - 0.5F,
                     "the last bar reaches the right edge");
        }
    }
}

void TestSpectrumView::barHeightsFollowTheLevels() {
    Mesh mesh;
    buildBars(mesh, std::vector<double>{0.0, 0.25, 0.5, 1.0}, {}, 100.0, 40.0, style());
    // Vertex 0 of each quad is its top-left corner.
    QCOMPARE(mesh.vertices[1 * 4].y, 30.0F);
    QCOMPARE(mesh.vertices[2 * 4].y, 20.0F);
    QCOMPARE(mesh.vertices[3 * 4].y, 0.0F);
    // The bottom of every bar is the bottom of the display.
    for (std::size_t i = 0; i < 4; ++i) {
        QCOMPARE(mesh.vertices[i * 4 + 2].y, 40.0F);
    }
}

void TestSpectrumView::gradientFollowsHeightNotBar() {
    Mesh mesh;
    buildBars(mesh, std::vector<double>{0.1, 1.0}, {}, 100.0, 40.0, style());
    // Bottoms are `start` for every bar; a full bar ends in `end`; a short one has not got that
    // far.
    QCOMPARE(mesh.vertices[2].b, std::uint8_t{255});
    QCOMPARE(mesh.vertices[2].r, std::uint8_t{0});
    QCOMPARE(mesh.vertices[4 + 0].r, std::uint8_t{255}); // top of the loud bar
    QCOMPARE(mesh.vertices[4 + 0].b, std::uint8_t{0});
    QVERIFY(mesh.vertices[0].r < 60); // top of the quiet bar: still bluish
    QVERIFY(mesh.vertices[0].b > 200);
}

void TestSpectrumView::silentBarsKeepABaseline() {
    Mesh mesh;
    buildBars(mesh, std::vector<double>{0.0, 0.0}, {}, 100.0, 40.0, style());
    QCOMPARE(mesh.vertices[0].y, 39.0F); // one pixel high
    QCOMPARE(mesh.vertices[2].y, 40.0F);
}

void TestSpectrumView::peakCapsSitAboveTheirBars() {
    Mesh mesh;
    const std::vector<double> levels{0.25, 0.25};
    const std::vector<double> peaks{0.75, 0.25}; // the second cap rests on its bar
    buildBars(mesh, levels, peaks, 100.0, 40.0, style());
    QCOMPARE(mesh.vertices.size(), std::size_t{4 * 4}); // two bars + two caps
    // The first cap hovers at 75 %: y in [8, 10] (2 px thick, top edge of the 75 % line is y = 10).
    const auto& capTop = mesh.vertices[4 * 1 + 0 + 4]; // bar0 quad, then cap0 quad
    Q_UNUSED(capTop)
    float hovering = -1.0F;
    for (const ColoredVertex& v : mesh.vertices) {
        if (v.r == 255 && v.g == 255 && v.b == 255) { // the white cap colour
            hovering = hovering < 0 ? v.y : std::min(hovering, v.y);
        }
    }
    QCOMPARE(hovering, 8.0F);
    // No cap ever overlaps its bar (it ends where the bar starts, at most).
    for (std::size_t q = 0; q < mesh.vertices.size(); q += 4) {
        QVERIFY(mesh.vertices[q].y >= 0.0F);
        QVERIFY(mesh.vertices[q + 3].y <= 40.0F);
    }
    // Without peak data (or of the wrong length) there are no caps.
    Mesh bare;
    buildBars(bare, levels, std::vector<double>{0.5}, 100.0, 40.0, style());
    QCOMPARE(bare.vertices.size(), std::size_t{8});
}

void TestSpectrumView::hostileLevelsDoNotBreakBars() {
    Mesh mesh;
    buildBars(mesh, std::vector<double>{std::nan(""), -4.0, 9.0, INFINITY}, {}, 100.0, 40.0,
              style());
    QCOMPARE(mesh.vertices.size(), std::size_t{16});
    const auto [lo, hi] = verticalExtent(mesh);
    QVERIFY(lo >= 0.0F);
    QVERIFY(hi <= 40.0F);
    // Nothing to draw into: no output, no crash.
    Mesh none;
    buildBars(none, std::vector<double>{}, {}, 100.0, 40.0, style());
    buildBars(none, std::vector<double>{0.5}, {}, 0.0, 40.0, style());
    buildBars(none, std::vector<double>{0.5}, {}, 100.0, -1.0, style());
    QVERIFY(none.empty());
}

void TestSpectrumView::manyBarsStayWithinSixteenBitIndices() {
    Mesh mesh;
    const std::vector<double> levels(40000, 0.5);
    BarStyle s = style();
    s.gap = 0.0;
    buildBars(mesh, levels, levels, 40000.0, 40.0, s);
    QVERIFY(mesh.vertices.size() <= 65535);
    for (const std::uint16_t index : mesh.indices) {
        QVERIFY(index < mesh.vertices.size());
    }
}

void TestSpectrumView::scopeStaysInsideTheDisplay() {
    Mesh mesh;
    std::vector<double> samples(512);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        samples[i] = (i % 2 == 0 ? 1.0 : -1.0) * 5.0; // out of range on purpose
    }
    samples[3] = std::nan("");
    buildScope(mesh, samples, 200.0, 40.0, 2.0, kStart, kEnd);
    QVERIFY(!mesh.empty());
    const auto [lo, hi] = verticalExtent(mesh);
    QVERIFY(lo >= 0.0F);
    QVERIFY(hi <= 40.0F);
    for (const std::uint16_t index : mesh.indices) {
        QVERIFY(index < mesh.vertices.size());
    }
    QVERIFY(mesh.vertices.front().x == 0.0F);
    QCOMPARE(mesh.vertices.back().x, 200.0F);
    // A flat line sits on the centre and takes the centre colour.
    Mesh flat;
    buildScope(flat, std::vector<double>(64, 0.0), 100.0, 40.0, 2.0, kStart, kEnd);
    QCOMPARE(flat.vertices[0].y, 19.0F);
    QCOMPARE(flat.vertices[1].y, 21.0F);
    QCOMPARE(flat.vertices[0].b, std::uint8_t{255});
}

void TestSpectrumView::scopeKeepsTheLoudestSampleWhenReduced() {
    Mesh mesh;
    std::vector<double> samples(4096, 0.0);
    samples[1234] = 1.0; // a single spike among 4096 samples shown on 100 pixels
    buildScope(mesh, samples, 100.0, 40.0, 1.0, kStart, kEnd);
    QVERIFY(mesh.vertices.size() <= 200);
    const auto [lo, hi] = verticalExtent(mesh);
    Q_UNUSED(hi)
    QVERIFY2(lo < 5.0F, "the spike reaches the top of the display");
}

void TestSpectrumView::scopeNeedsTwoSamples() {
    Mesh mesh;
    buildScope(mesh, std::vector<double>{}, 100.0, 40.0, 1.0, kStart, kEnd);
    buildScope(mesh, std::vector<double>{0.5}, 100.0, 40.0, 1.0, kStart, kEnd);
    buildScope(mesh, std::vector<double>(10, 0.5), 0.0, 40.0, 1.0, kStart, kEnd);
    QVERIFY(mesh.empty());
}

void TestSpectrumView::premultipliedColours() {
    Mesh mesh;
    BarStyle s = style();
    s.start = QColor(200, 100, 50, 128);
    s.end = s.start;
    buildBars(mesh, std::vector<double>{1.0}, {}, 10.0, 10.0, s);
    const ColoredVertex v = mesh.vertices[2];
    QCOMPARE(v.a, std::uint8_t{128});
    QVERIFY(std::abs(v.r - 100) <= 1); // 200 × 128/255
    QVERIFY(std::abs(v.g - 50) <= 1);
}

namespace {

/// A window drawn by the GPU renderer. Qt's software backend cannot draw custom geometry nodes and
/// the `offscreen` platform has no GPU, so the on-screen tests skip themselves there (CI) and run
/// on a real display.
struct GpuWindow {
    GpuWindow() {
        window.resize(120, 60);
        window.setColor(Qt::black);
    }
    QQuickWindow window;
};

bool canDrawOnScreen() {
    return QGuiApplication::platformName() != QLatin1String("offscreen");
}

QImage render(QQuickWindow& window) {
    window.show();
    if (!QTest::qWaitForWindowExposed(&window)) {
        return {};
    }
    // The scene graph is set up asynchronously after the window is exposed: grab until it has
    // painted something (or give up after a second).
    QImage image;
    for (int attempt = 0; attempt < 20; ++attempt) {
        QTest::qWait(50);
        image = window.grabWindow();
        if (!image.isNull() && attempt >= 2) {
            break;
        }
    }
    return image;
}

} // namespace

void TestSpectrumView::itemDrawsBarsOnScreen() {
    GpuWindow holder;
    if (!canDrawOnScreen()) {
        QSKIP("needs a real display (no GPU on the offscreen platform)");
    }
    SpectrumView view;
    view.setParentItem(holder.window.contentItem());
    view.setSize(QSizeF(120, 60));
    view.setStartColor(QColor(0, 255, 0));
    view.setEndColor(QColor(0, 255, 0));
    view.setPeakHold(false);
    view.setBarGap(0);
    view.setBands({1.0, 0.0, 1.0, 0.0});
    QImage image = render(holder.window);
    if (image.isNull()) {
        QSKIP("no window could be shown on this platform");
    }
    image = image.convertToFormat(QImage::Format_ARGB32);
    // 4 bars of 30 px: the first and third are full height, the second and fourth are empty
    // (apart from a 1 px baseline at the bottom).
    QCOMPARE(image.pixelColor(15, 5), QColor(0, 255, 0));
    QCOMPARE(image.pixelColor(75, 30), QColor(0, 255, 0));
    QCOMPARE(image.pixelColor(45, 5), QColor(0, 0, 0));
    QCOMPARE(image.pixelColor(105, 30), QColor(0, 0, 0));
    QCOMPARE(image.pixelColor(45, 59), QColor(0, 255, 0)); // the baseline

    // Off: nothing is drawn any more.
    view.setMode(SpectrumView::Off);
    image = render(holder.window).convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(image.pixelColor(15, 5), QColor(0, 0, 0));
}

void TestSpectrumView::itemDrawsNothingWhenOff() {
    GpuWindow holder;
    if (!canDrawOnScreen()) {
        QSKIP("needs a real display (no GPU on the offscreen platform)");
    }
    SpectrumView view;
    view.setParentItem(holder.window.contentItem());
    view.setSize(QSizeF(120, 60));
    view.setMode(SpectrumView::Off);
    view.setBands({1.0, 1.0});
    QImage image = render(holder.window);
    if (image.isNull()) {
        QSKIP("no window could be shown on this platform");
    }
    image = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); y += 7) {
        for (int x = 0; x < image.width(); x += 7) {
            QCOMPARE(image.pixelColor(x, y), QColor(0, 0, 0));
        }
    }
}

QTEST_MAIN(TestSpectrumView)
#include "test_spectrumview.moc"
