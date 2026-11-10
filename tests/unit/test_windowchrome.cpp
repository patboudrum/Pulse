#include "ui/WindowChrome.h"

#include <QSignalSpy>
#include <QWindow>
#include <QtTest>

#include <memory>

namespace {

/// Records calls so tests can assert on what the controller asked the platform to do.
class FakeWindowEffects final : public pulse::platform::IWindowEffects {
public:
    [[nodiscard]] QString backendName() const override { return QStringLiteral("fake"); }
    [[nodiscard]] bool isBlurAvailable() const override { return available; }
    bool setBlurBehind(QWindow* window, bool enabled, const QRegion& region) override {
        ++calls;
        lastWindow = window;
        lastEnabled = enabled;
        lastRegion = region;
        return enabled;
    }

    bool available = true;
    int calls = 0;
    QWindow* lastWindow = nullptr;
    bool lastEnabled = false;
    QRegion lastRegion;
};

} // namespace

class TestWindowChrome : public QObject {
    Q_OBJECT

private slots:
    void backendNameIsForwarded();
    void nothingAppliedWithoutWindow();
    void nothingAppliedWhileHidden();
    void blurEnabledWhenVisibleAndAvailable();
    void unavailableBackendKeepsOpaqueFallback();
    void reduceTransparencyDisablesBlur();
    void stateChangedEmittedOnlyOnChange();
    void roundedRegionCutsCorners();
    void roundedRegionWithoutRadiusIsFullRect();
    void roundedRegionRadiusIsClamped();
};

namespace {

struct Fixture {
    Fixture() {
        auto fake = std::make_unique<FakeWindowEffects>();
        effects = fake.get();
        chrome = std::make_unique<pulse::ui::WindowChrome>(std::move(fake));
        window.resize(200, 100);
    }

    FakeWindowEffects* effects = nullptr; // owned by chrome
    std::unique_ptr<pulse::ui::WindowChrome> chrome;
    QWindow window;
};

} // namespace

void TestWindowChrome::backendNameIsForwarded() {
    Fixture f;
    QCOMPARE(f.chrome->backendName(), QStringLiteral("fake"));
}

void TestWindowChrome::nothingAppliedWithoutWindow() {
    Fixture f;
    f.chrome->refresh();
    QCOMPARE(f.effects->calls, 0);
    QVERIFY(!f.chrome->blurActive());
    QVERIFY(!f.chrome->blurSupported());
}

void TestWindowChrome::nothingAppliedWhileHidden() {
    Fixture f;
    f.chrome->setWindow(&f.window);
    QCOMPARE(f.effects->calls, 0);
    QVERIFY(!f.chrome->blurActive());
}

void TestWindowChrome::blurEnabledWhenVisibleAndAvailable() {
    Fixture f;
    f.chrome->setWindow(&f.window);
    f.window.show();

    QVERIFY(f.chrome->blurSupported());
    QVERIFY(f.chrome->blurActive());
    QVERIFY(f.effects->lastEnabled);
    QCOMPARE(f.effects->lastWindow, &f.window);
    QVERIFY(!f.effects->lastRegion.isEmpty());
}

void TestWindowChrome::unavailableBackendKeepsOpaqueFallback() {
    Fixture f;
    f.effects->available = false;
    f.chrome->setWindow(&f.window);
    f.window.show();

    QVERIFY(!f.chrome->blurSupported());
    QVERIFY(!f.chrome->blurActive());
    QCOMPARE(f.effects->calls, 0);
}

void TestWindowChrome::reduceTransparencyDisablesBlur() {
    Fixture f;
    f.chrome->setWindow(&f.window);
    f.window.show();
    QVERIFY(f.chrome->blurActive());

    f.chrome->setReduceTransparency(true);
    QVERIFY(f.chrome->blurSupported());
    QVERIFY(!f.chrome->blurActive());
    QVERIFY(!f.effects->lastEnabled);

    f.chrome->setReduceTransparency(false);
    QVERIFY(f.chrome->blurActive());
    QVERIFY(f.effects->lastEnabled);
}

void TestWindowChrome::stateChangedEmittedOnlyOnChange() {
    Fixture f;
    f.chrome->setWindow(&f.window);
    f.window.show();

    QSignalSpy spy(f.chrome.get(), &pulse::ui::WindowChrome::stateChanged);
    f.chrome->refresh();
    QCOMPARE(spy.count(), 0);

    f.chrome->setReduceTransparency(true);
    QCOMPARE(spy.count(), 1);
}

void TestWindowChrome::roundedRegionCutsCorners() {
    const QRegion region = pulse::ui::WindowChrome::roundedRegion(QSize(200, 100), 12);
    QVERIFY(!region.contains(QPoint(0, 0)));
    QVERIFY(!region.contains(QPoint(199, 0)));
    QVERIFY(!region.contains(QPoint(0, 99)));
    QVERIFY(!region.contains(QPoint(199, 99)));
    QVERIFY(region.contains(QPoint(100, 0)));
    QVERIFY(region.contains(QPoint(0, 50)));
    QVERIFY(region.contains(QPoint(100, 50)));
    QVERIFY(region.contains(QPoint(100, 99)));
    QCOMPARE(region.boundingRect(), QRect(0, 0, 200, 100));
}

void TestWindowChrome::roundedRegionWithoutRadiusIsFullRect() {
    const QRegion region = pulse::ui::WindowChrome::roundedRegion(QSize(80, 40), 0);
    QCOMPARE(region, QRegion(QRect(0, 0, 80, 40)));
}

void TestWindowChrome::roundedRegionRadiusIsClamped() {
    // Radius larger than half of the smallest side must not produce an invalid region.
    const QRegion region = pulse::ui::WindowChrome::roundedRegion(QSize(40, 20), 500);
    QVERIFY(!region.isEmpty());
    QVERIFY(region.contains(QPoint(20, 10)));
}

QTEST_MAIN(TestWindowChrome)
#include "test_windowchrome.moc"
