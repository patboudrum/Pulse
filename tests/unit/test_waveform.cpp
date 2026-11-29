// The waveform of a track (phase 9.4): the decoder-side analysis (`analyzeWaveform`,
// `reduceToPeaks`) on WAV files of a known loudness, the bar layout of the view, and the view drawn
// for real when a display is there.

#include "WavFile.h"
#include "audio/WaveformAnalyzer.h"
#include "ui/WaveformView.h"

#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <limits>
#include <optional>
#include <vector>

using namespace pulse::audio;
using pulse::test::writeWav;
using pulse::ui::layoutWaveformBars;
using pulse::ui::WaveformBar;
using pulse::ui::WaveformView;

namespace {

std::filesystem::path pathOf(const QString& s) {
    return std::filesystem::path(QFile::encodeName(s).toStdString());
}

bool nearly(double a, double b, double tolerance) {
    return std::abs(a - b) <= tolerance;
}

} // namespace

class TestWaveform : public QObject {
    Q_OBJECT

private slots:
    void reductionTakesTheLargestOfEachSlice();
    void reductionNeverMakesMoreSlicesThanBlocks();
    void reductionCoversEveryBlockOnce_data();
    void reductionCoversEveryBlockOnce();
    void reductionNormalisesToTheLoudest();
    void reductionOfNothingIsNothing();
    void aLoudSecondAfterAQuietOneShowsUp();
    void theDurationIsWhatWasDecoded();
    void aSilentTrackStaysAtZero();
    void aShortTrackGetsFewBuckets();
    void aLowSampleRateFileWorks();
    void aRealFixtureIsAnalysed_data();
    void aRealFixtureIsAnalysed();
    void filesThatAreNotAudioGiveNothing();
    void aCancelledAnalysisGivesNothing();
    void cancellingWhileItRunsStopsIt();

    void layoutFillsTheWidthWithoutOverlap();
    void layoutNeverHasMoreBarsThanPeaks();
    void layoutBarHeightsFollowThePeaks();
    void layoutKeepsASilentTrackVisible();
    void layoutSurvivesHostileInput();
    void layoutIsCappedForHugeWidths();
    void viewDrawsBarsOnScreen();
};

void TestWaveform::reductionTakesTheLargestOfEachSlice() {
    const std::vector<float> blocks{0.1F, 0.4F, 0.2F, 0.8F, 0.3F, 0.2F};
    const std::vector<float> peaks = reduceToPeaks(blocks, 3);
    QCOMPARE(peaks.size(), std::size_t{3});
    // slices {0.1, 0.4} {0.2, 0.8} {0.3, 0.2}, then divided by 0.8
    QVERIFY(nearly(peaks[0], 0.5, 1e-6));
    QVERIFY(nearly(peaks[1], 1.0, 1e-6));
    QVERIFY(nearly(peaks[2], 0.375, 1e-6));
}

void TestWaveform::reductionNeverMakesMoreSlicesThanBlocks() {
    QCOMPARE(reduceToPeaks({0.5F, 1.0F}, 2000).size(), std::size_t{2});
    QCOMPARE(reduceToPeaks({0.5F}, 2000).size(), std::size_t{1});
    QCOMPARE(reduceToPeaks(std::vector<float>(10000, 0.5F), 2000).size(), std::size_t{2000});
}

void TestWaveform::reductionCoversEveryBlockOnce_data() {
    QTest::addColumn<int>("blocks");
    QTest::addColumn<int>("buckets");
    for (const int blocks : {1, 2, 7, 100, 1999, 2000, 2001, 4321, 45001}) {
        QTest::addRow("%d blocks", blocks) << blocks << 2000;
    }
    QTest::newRow("odd split") << 1000 << 7;
}

void TestWaveform::reductionCoversEveryBlockOnce() {
    QFETCH(int, blocks);
    QFETCH(int, buckets);
    // One loud block anywhere must show in exactly one slice (none is skipped, none is counted
    // twice), whatever the ratio of blocks to slices.
    for (const int at : {0, blocks / 2, blocks - 1}) {
        std::vector<float> data(static_cast<std::size_t>(blocks), 0.1F);
        data[static_cast<std::size_t>(at)] = 1.0F;
        const std::vector<float> peaks = reduceToPeaks(data, static_cast<std::size_t>(buckets));
        QCOMPARE(static_cast<int>(std::count(peaks.begin(), peaks.end(), 1.0F)), 1);
    }
}

void TestWaveform::reductionNormalisesToTheLoudest() {
    const std::vector<float> peaks = reduceToPeaks({0.25F, 0.125F}, 2);
    QVERIFY(nearly(peaks[0], 1.0, 1e-6));
    QVERIFY(nearly(peaks[1], 0.5, 1e-6));
}

void TestWaveform::reductionOfNothingIsNothing() {
    QVERIFY(reduceToPeaks({}, 100).empty());
    QVERIFY(reduceToPeaks({0.5F}, 0).empty());
    const std::vector<float> silent = reduceToPeaks({0.0F, 0.0F, 0.0F}, 3);
    QCOMPARE(silent.size(), std::size_t{3});
    for (const float v : silent) {
        QCOMPARE(v, 0.0F); // not NaN: nothing is divided by a zero maximum
    }
}

void TestWaveform::aLoudSecondAfterAQuietOneShowsUp() {
    QTemporaryDir dir;
    const QString file = dir.filePath("steps.wav");
    // 0-2 s at 25 %, 2-4 s at 100 %.
    QVERIFY(writeWav(file, 4.0, [](double t) { return t < 2.0 ? 0.25 : 1.0; }));
    const auto waveform = analyzeWaveform(pathOf(file), 4);
    QVERIFY(waveform.has_value());
    QCOMPARE(waveform->peaks.size(), std::size_t{4});
    QVERIFY(nearly(waveform->peaks[0], 0.25, 0.03));
    QVERIFY(nearly(waveform->peaks[1], 0.25, 0.03));
    QVERIFY(nearly(waveform->peaks[2], 1.0, 0.03));
    QVERIFY(nearly(waveform->peaks[3], 1.0, 0.03));

    // More slices than seconds: the quiet half is still in the first half of the picture.
    const auto fine = analyzeWaveform(pathOf(file), 2000);
    QVERIFY(fine.has_value());
    QCOMPARE(fine->peaks.size(),
             std::size_t{125}); // 4 s = 32 000 frames at 8 kHz = 125 blocks of 32 ms
    const std::size_t n = fine->peaks.size();
    QVERIFY(fine->peaks[n / 4] < 0.4F);
    QVERIFY(fine->peaks[3 * n / 4] > 0.9F);
}

void TestWaveform::theDurationIsWhatWasDecoded() {
    QTemporaryDir dir;
    const QString file = dir.filePath("three.wav");
    QVERIFY(writeWav(file, 3.0, [](double) { return 0.5; }));
    const auto waveform = analyzeWaveform(pathOf(file));
    QVERIFY(waveform.has_value());
    QVERIFY(nearly(waveform->durationSeconds, 3.0, 0.02));
}

void TestWaveform::aSilentTrackStaysAtZero() {
    QTemporaryDir dir;
    const QString file = dir.filePath("silent.wav");
    QVERIFY(writeWav(file, 1.0, [](double) { return 0.0; }));
    const auto waveform = analyzeWaveform(pathOf(file), 10);
    QVERIFY(waveform.has_value());
    QVERIFY(!waveform->peaks.empty());
    for (const float v : waveform->peaks) {
        QCOMPARE(v, 0.0F);
    }
}

void TestWaveform::aShortTrackGetsFewBuckets() {
    QTemporaryDir dir;
    const QString file = dir.filePath("blip.wav");
    QVERIFY(writeWav(file, 0.1, [](double) { return 0.8; }));
    const auto waveform = analyzeWaveform(pathOf(file), 2000);
    QVERIFY(waveform.has_value());
    // 0.1 s is 800 frames at the analysis rate: four blocks, never 2000 invented slices.
    QVERIFY(waveform->peaks.size() >= 3);
    QVERIFY(waveform->peaks.size() <= 5);
}

void TestWaveform::aLowSampleRateFileWorks() {
    QTemporaryDir dir;
    const QString file = dir.filePath("low.wav");
    QVERIFY(writeWav(file, 2.0, [](double) { return 0.6; }, 8000));
    const auto waveform = analyzeWaveform(pathOf(file), 8);
    QVERIFY(waveform.has_value());
    QCOMPARE(waveform->peaks.size(), std::size_t{8});
    QVERIFY(nearly(waveform->durationSeconds, 2.0, 0.05));
}

void TestWaveform::aRealFixtureIsAnalysed_data() {
    QTest::addColumn<QString>("name");
    for (const char* name : {"sine.flac", "sine.mp3", "sine.ogg", "sine.opus", "sine.m4a",
                             "sine.wma", "mono_22k.ogg"}) {
        QTest::newRow(name) << QString::fromLatin1(name);
    }
}

void TestWaveform::aRealFixtureIsAnalysed() {
    QFETCH(QString, name);
    const QString file = QString::fromUtf8(PULSE_SOURCE_DIR) + "/tests/data/" + name;
    const auto waveform = analyzeWaveform(pathOf(file), 10);
    QVERIFY2(waveform.has_value(), qPrintable(name));
    QVERIFY(!waveform->peaks.empty());
    QVERIFY(nearly(waveform->durationSeconds, 1.0, 0.15)); // every fixture is a second long
    // A steady tone: every slice is about as loud as the loudest.
    QVERIFY(waveform->peaks[waveform->peaks.size() / 2] > 0.5F);
}

void TestWaveform::filesThatAreNotAudioGiveNothing() {
    QTemporaryDir dir;
    QVERIFY(!analyzeWaveform(pathOf(dir.filePath("missing.wav"))).has_value());
    QVERIFY(!analyzeWaveform(pathOf(dir.path())).has_value()); // a folder

    const QString empty = dir.filePath("empty.wav");
    QVERIFY(QFile(empty).open(QIODevice::WriteOnly));
    QVERIFY(!analyzeWaveform(pathOf(empty)).has_value());

    const QString text = dir.filePath("notes.mp3");
    QFile file(text);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("this is not an audio file at all, however it is named\n");
    file.close();
    QVERIFY(!analyzeWaveform(pathOf(text)).has_value());

    // A WAV header that promises samples and brings none.
    const QString header = dir.filePath("headeronly.wav");
    QVERIFY(writeWav(header, 0.0, [](double) { return 0.5; }));
    QVERIFY(!analyzeWaveform(pathOf(header)).has_value());
}

void TestWaveform::aCancelledAnalysisGivesNothing() {
    QTemporaryDir dir;
    const QString file = dir.filePath("a.wav");
    QVERIFY(writeWav(file, 2.0, [](double) { return 0.5; }));
    std::atomic<bool> cancel{true};
    QVERIFY(!analyzeWaveform(pathOf(file), 100, &cancel).has_value());
    cancel = false;
    QVERIFY(analyzeWaveform(pathOf(file), 100, &cancel).has_value());
}

void TestWaveform::cancellingWhileItRunsStopsIt() {
    QTemporaryDir dir;
    const QString file = dir.filePath("long.wav");
    QVERIFY(writeWav(file, 600.0, [](double) { return 0.5; }, 8000)); // ten minutes
    std::atomic<bool> cancel{false};
    QElapsedTimer clock;
    clock.start();
    std::optional<Waveform> result;
    QThread* worker =
        QThread::create([&] { result = analyzeWaveform(pathOf(file), 100, &cancel); });
    worker->start();
    QTest::qWait(5);
    cancel = true;
    QVERIFY(worker->wait(10000));
    delete worker;
    // Either it was stopped (nothing) or it had already finished (a very fast machine): it never
    // hangs.
    QVERIFY(!result.has_value() || result->peaks.size() == 100);
    QVERIFY(clock.elapsed() < 10000);
}

// ---- the layout of the bars --------------------------------------------------------------------

void TestWaveform::layoutFillsTheWidthWithoutOverlap() {
    const std::vector<double> peaks(1000, 0.5);
    const auto bars = layoutWaveformBars(peaks, 300.0, 56.0, 2.0, 1.0, 1.0);
    QCOMPARE(bars.size(), std::size_t{100}); // (300 + 1) / 3
    QCOMPARE(bars.front().x, 0.0);
    QVERIFY(
        nearly(bars.back().x + bars.back().width, 300.0, 1e-9)); // the last bar ends at the edge
    for (std::size_t i = 1; i < bars.size(); ++i) {
        QVERIFY(bars[i].x >= bars[i - 1].x + bars[i - 1].width - 1e-9); // never overlapping
    }
}

void TestWaveform::layoutNeverHasMoreBarsThanPeaks() {
    const auto bars =
        layoutWaveformBars(std::vector<double>{0.3, 0.9, 0.4}, 600.0, 56.0, 2.0, 1.0, 1.0);
    QCOMPARE(bars.size(), std::size_t{3});
    QVERIFY(nearly(bars.back().x + bars.back().width, 600.0, 1e-9)); // spread over the whole width
    QVERIFY(layoutWaveformBars(std::vector<double>{0.3}, 600.0, 56.0, 2.0, 1.0, 1.0).size() == 1);
}

void TestWaveform::layoutBarHeightsFollowThePeaks() {
    const auto bars =
        layoutWaveformBars(std::vector<double>{0.0, 0.25, 0.5, 1.0}, 12.0, 40.0, 2.0, 1.0, 1.0);
    QCOMPARE(bars.size(), std::size_t{4});
    QVERIFY(nearly(bars[1].height, 10.0, 1e-9));
    QVERIFY(nearly(bars[2].height, 20.0, 1e-9));
    QVERIFY(nearly(bars[3].height, 40.0, 1e-9));
    for (const WaveformBar& bar : bars) {
        QVERIFY(nearly(bar.y + bar.height / 2.0, 20.0, 1e-9)); // mirrored about the middle line
    }
}

void TestWaveform::layoutKeepsASilentTrackVisible() {
    const auto bars = layoutWaveformBars(std::vector<double>(50, 0.0), 150.0, 56.0, 2.0, 1.0, 1.0);
    QVERIFY(!bars.empty());
    for (const WaveformBar& bar : bars) {
        QCOMPARE(bar.height, 1.0); // a line, not nothing
    }
}

void TestWaveform::layoutSurvivesHostileInput() {
    const double nan = std::nan("");
    const double inf = std::numeric_limits<double>::infinity();
    const auto bars = layoutWaveformBars(std::vector<double>{nan, inf, -3.0, 7.0, 0.5}, 15.0, 20.0,
                                         2.0, 1.0, 1.0);
    QVERIFY(!bars.empty());
    for (const WaveformBar& bar : bars) {
        QVERIFY(std::isfinite(bar.x) && std::isfinite(bar.y) && std::isfinite(bar.height));
        QVERIFY(bar.height >= 1.0 && bar.height <= 20.0);
        QVERIFY(bar.y >= 0.0 && bar.y + bar.height <= 20.0 + 1e-9);
    }
    QVERIFY(layoutWaveformBars({}, 100.0, 50.0, 2.0, 1.0, 1.0).empty());
    QVERIFY(layoutWaveformBars(std::vector<double>{0.5}, 0.0, 50.0, 2.0, 1.0, 1.0).empty());
    QVERIFY(layoutWaveformBars(std::vector<double>{0.5}, 100.0, -1.0, 2.0, 1.0, 1.0).empty());
    QVERIFY(layoutWaveformBars(std::vector<double>{0.5}, 100.0, 50.0, 0.0, 1.0, 1.0).empty());
    QVERIFY(layoutWaveformBars(std::vector<double>{0.5}, 100.0, 50.0, 2.0, -5.0, 1.0).size() == 1);
}

void TestWaveform::layoutIsCappedForHugeWidths() {
    // 4 vertices a bar and 16-bit indices: a very wide item must not ask for more than they can
    // address.
    const auto bars =
        layoutWaveformBars(std::vector<double>(100000, 0.5), 1.0e6, 50.0, 2.0, 1.0, 1.0);
    QVERIFY(bars.size() <= 8000);
    QVERIFY(bars.size() * 4 <= 65535);
}

void TestWaveform::viewDrawsBarsOnScreen() {
    // Qt's software backend cannot draw custom geometry nodes and the offscreen platform has no
    // GPU: like the spectrum view's, this test runs on a real display only.
    if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
        QSKIP("needs a real display (no GPU on the offscreen platform)");
    }
    QQuickWindow window;
    window.resize(120, 60);
    window.setColor(Qt::black);
    WaveformView view;
    view.setParentItem(window.contentItem());
    view.setSize(QSizeF(120, 60));
    view.setColor(QColor(0, 255, 0));
    view.setBarWidth(2);
    view.setBarGap(1);
    view.setPeaks({1.0, 0.0, 1.0, 0.0});
    window.show();
    if (!QTest::qWaitForWindowExposed(&window)) {
        QSKIP("no window could be shown on this platform");
    }
    QImage image;
    for (int attempt = 0; attempt < 20; ++attempt) {
        QTest::qWait(50);
        image = window.grabWindow();
        if (!image.isNull() && attempt >= 2) {
            break;
        }
    }
    if (image.isNull()) {
        QSKIP("no window could be grabbed on this platform");
    }
    image = image.convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(view.barCount(), 4);
    // Four bars across 120 px (at x 0, 39, 79, 118): the first and third are full height, the
    // others a 1 px line.
    QCOMPARE(image.pixelColor(1, 30), QColor(0, 255, 0));
    QCOMPARE(image.pixelColor(1, 2), QColor(0, 255, 0));
    QCOMPARE(image.pixelColor(80, 2), QColor(0, 255, 0));
    QCOMPARE(image.pixelColor(40, 2), QColor(0, 0, 0));
    QCOMPARE(image.pixelColor(119, 2), QColor(0, 0, 0));
}

QTEST_MAIN(TestWaveform)
#include "test_waveform.moc"
