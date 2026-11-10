#include "core/AppInfo.h"

#include <QtTest>

#include <algorithm>

class TestAppInfo : public QObject {
    Q_OBJECT

private slots:
    void nameIsPulse() { QCOMPARE(pulse::core::appName(), std::string_view("PULSE")); }

    void versionIsSemantic() {
        const auto version = pulse::core::appVersion();
        QVERIFY(!version.empty());
        QCOMPARE(std::count(version.begin(), version.end(), '.'), 2);
    }

    void appIdIsReverseDns() {
        QCOMPARE(pulse::core::appId(), std::string_view("org.pulseplayer.Pulse"));
    }
};

QTEST_APPLESS_MAIN(TestAppInfo)
#include "test_appinfo.moc"
