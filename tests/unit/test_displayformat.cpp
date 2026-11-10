#include "ui/DisplayFormat.h"

#include <QtTest>

#include <limits>

using pulse::ui::DisplayFormat;

class TestDisplayFormat : public QObject {
    Q_OBJECT

private slots:
    void elapsedClock_data();
    void elapsedClock();
    void remainingClock_data();
    void remainingClock();
    void invalidInputsNeverBreakTheClock();
    void kilohertz_data();
    void kilohertz();
};

void TestDisplayFormat::elapsedClock_data() {
    QTest::addColumn<double>("position");
    QTest::addColumn<QString>("expected");

    QTest::newRow("start") << 0.0 << "00:00";
    QTest::newRow("truncated, not rounded") << 59.99 << "00:59";
    QTest::newRow("one minute") << 60.0 << "01:00";
    QTest::newRow("typical") << 187.4 << "03:07";
    QTest::newRow("just under an hour") << 3599.9 << "59:59";
    QTest::newRow("one hour") << 3600.0 << "1:00:00";
    QTest::newRow("hours") << 3723.0 << "1:02:03";
    QTest::newRow("long") << 36000.0 << "10:00:00";
}

void TestDisplayFormat::elapsedClock() {
    QFETCH(double, position);
    QFETCH(QString, expected);
    // The duration plays no part in the elapsed time.
    QCOMPARE(DisplayFormat::clock(position, 240.0, false), expected);
    QCOMPARE(DisplayFormat::clock(position, 0.0, false), expected);
}

void TestDisplayFormat::remainingClock_data() {
    QTest::addColumn<double>("position");
    QTest::addColumn<double>("duration");
    QTest::addColumn<QString>("expected");

    QTest::newRow("start of the track") << 0.0 << 204.4 << "-03:25";
    QTest::newRow("rounded up, so it ends on 0") << 203.5 << 204.4 << "-00:01";
    QTest::newRow("exact") << 60.0 << 180.0 << "-02:00";
    QTest::newRow("at the very end") << 204.4 << 204.4 << "-00:00";
    QTest::newRow("past the end") << 205.0 << 204.4 << "-00:00";
    QTest::newRow("hours") << 0.0 << 3723.0 << "-1:02:03";
    QTest::newRow("unknown length") << 12.0 << 0.0 << "--:--";
    QTest::newRow("negative length") << 12.0 << -5.0 << "--:--";
}

void TestDisplayFormat::remainingClock() {
    QFETCH(double, position);
    QFETCH(double, duration);
    QFETCH(QString, expected);
    QCOMPARE(DisplayFormat::clock(position, duration, true), expected);
}

void TestDisplayFormat::invalidInputsNeverBreakTheClock() {
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf = std::numeric_limits<double>::infinity();

    QCOMPARE(DisplayFormat::clock(-3.0, 100.0, false), QStringLiteral("00:00"));
    QCOMPARE(DisplayFormat::clock(nan, 100.0, false), QStringLiteral("00:00"));
    QCOMPARE(DisplayFormat::clock(inf, 100.0, false).isEmpty(), false);
    QCOMPARE(DisplayFormat::clock(nan, nan, true), QStringLiteral("--:--"));
    QCOMPARE(DisplayFormat::clock(0.0, inf, true), QStringLiteral("--:--"));
    // A NaN position counts as the start of the track.
    QCOMPARE(DisplayFormat::clock(nan, 90.0, true), QStringLiteral("-01:30"));
    QCOMPARE(DisplayFormat::clock(-10.0, 90.0, true), QStringLiteral("-01:40"));
}

void TestDisplayFormat::kilohertz_data() {
    QTest::addColumn<int>("hertz");
    QTest::addColumn<QString>("expected");

    QTest::newRow("44.1") << 44100 << "44.1";
    QTest::newRow("48") << 48000 << "48";
    QTest::newRow("96") << 96000 << "96";
    QTest::newRow("192") << 192000 << "192";
    QTest::newRow("22.05") << 22050 << "22.05";
    QTest::newRow("11.025") << 11025 << "11.025";
    QTest::newRow("8") << 8000 << "8";
    QTest::newRow("sub-kilohertz") << 500 << "0.5";
    QTest::newRow("zero") << 0 << "";
    QTest::newRow("negative") << -44100 << "";
}

void TestDisplayFormat::kilohertz() {
    QFETCH(int, hertz);
    QFETCH(QString, expected);
    QCOMPARE(DisplayFormat::kilohertz(hertz), expected);
}

QTEST_APPLESS_MAIN(TestDisplayFormat)
#include "test_displayformat.moc"
