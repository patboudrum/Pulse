#include "settings/Settings.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

using pulse::settings::Settings;

class TestSettings : public QObject {
    Q_OBJECT

private slots:
    void defaultsWhenFileIsMissing();
    void valuesSurviveARestart();
    void nothingIsWrittenUntilSomethingChanges();
    void changeNotifiesOnlyOnce();
    void languageIsNormalised();
    void invalidLanguageIsRejected();
    void invalidSkinIdIsRejected_data();
    void invalidSkinIdIsRejected();
    void outputDeviceIsPersistedAndValidated();
    void showRemainingTimeIsPersisted();
    void visualizationIsPersistedAndValidated();
    void volumeAndBalanceAreClampedAndPersistedLazily();
    void equalizerIsPersistedClampedAndValidated();
    void equalizerVisibilityIsPersisted();
    void playlistVisibilityIsPersisted();
    void shadedModulesArePersisted();
    void libraryModuleIsHiddenByDefaultAndRemembered();
    void libraryWatchingIsOnByDefaultAndRemembered();
    void trayOptionsAreRemembered();
    void trackNotificationsAreOffByDefaultAndRemembered();
    void reduceMotionIsOffByDefaultAndRemembered();
    void interfaceScaleIsValidatedAndRemembered();
    void savedInterfaceScaleIsReadWithoutSettings();
    void onlineLookupIsOffByDefaultAndRemembered();
    void albumArtModuleIsHiddenByDefaultAndRemembered();
    void lyricsModuleIsHiddenByDefaultAndRemembered();
    void bigClockAndWaveformAreHiddenByDefaultAndRemembered();
    void moduleOrderIsPersisted();
    void moduleOrderIsAlwaysValid();
    void layoutModeIsPersistedAndValidated();
    void oldModuleKeysAreStillReadAndMovedToTheLayout();
    void windowPlacementIsPersistedPerMode();
    void windowPlacementReadsGarbageAsNeverSaved();
    void detachedModeAndTheModuleWindowsAreRemembered();
    void shuffleAndRepeatArePersistedAndValidated();
    void malformedFileFallsBackToDefaults();
    void garbageFileDoesNotBreakAnything();
    void unreadableLocationKeepsWorkingInMemory();
    void defaultFilePathIsAnIniFile();
};

namespace {

QString pathIn(const QTemporaryDir& dir) {
    return dir.filePath(QStringLiteral("pulse.ini"));
}

void writeFile(const QString& path, const QByteArray& content) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

} // namespace

void TestSettings::defaultsWhenFileIsMissing() {
    QTemporaryDir dir;
    Settings settings(pathIn(dir));

    QCOMPARE(settings.language(), QStringLiteral("system"));
    QCOMPARE(settings.reduceTransparency(), false);
    QCOMPARE(settings.skin(), QStringLiteral("pulse-glass-dark"));
    QCOMPARE(settings.outputDevice(), QString()); // the system default
    QCOMPARE(settings.showRemainingTime(), false);
    QCOMPARE(settings.volume(), Settings::kDefaultVolume);
    QCOMPARE(settings.balance(), 0.0);
}

void TestSettings::valuesSurviveARestart() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        settings.setLanguage(QStringLiteral("fr"));
        settings.setReduceTransparency(true);
        settings.setSkin(QStringLiteral("pulse-neon"));
        settings.setOutputDevice(QStringLiteral("pulse:616c7361"));
    }

    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.language(), QStringLiteral("fr"));
    QCOMPARE(reloaded.reduceTransparency(), true);
    QCOMPARE(reloaded.skin(), QStringLiteral("pulse-neon"));
    QCOMPARE(reloaded.outputDevice(), QStringLiteral("pulse:616c7361"));
}

void TestSettings::showRemainingTimeIsPersisted() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QSignalSpy spy(&settings, &Settings::showRemainingTimeChanged);
        settings.setShowRemainingTime(true);
        settings.setShowRemainingTime(true); // same value: no second signal
        QCOMPARE(spy.count(), 1);
    }
    {
        Settings reloaded(pathIn(dir));
        QCOMPARE(reloaded.showRemainingTime(), true);
        reloaded.setShowRemainingTime(false);
    }
    Settings again(pathIn(dir));
    QCOMPARE(again.showRemainingTime(), false);

    // A hand-edited, malformed value falls back to the default.
    writeFile(pathIn(dir), "[display]\nshowRemainingTime=banana\n");
    Settings garbage(pathIn(dir));
    QCOMPARE(garbage.showRemainingTime(), false);
}

void TestSettings::visualizationIsPersistedAndValidated() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QCOMPARE(settings.visualization(), 0);
        QSignalSpy spy(&settings, &Settings::visualizationChanged);
        settings.setVisualization(1);
        settings.setVisualization(1); // same value: no second signal
        QCOMPARE(spy.count(), 1);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid visualization mode"));
        settings.setVisualization(Settings::kVisualizationModes); // refused
        QCOMPARE(settings.visualization(), 1);
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.visualization(), 1);

    // A hand-edited, malformed or out-of-range value falls back to the default.
    for (const char* bad : {"banana", "-1", "3", "99"}) {
        writeFile(pathIn(dir), QByteArray("[display]\nvisualization=") + bad + "\n");
        Settings garbage(pathIn(dir));
        QCOMPARE(garbage.visualization(), 0);
    }
}

void TestSettings::volumeAndBalanceAreClampedAndPersistedLazily() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QSignalSpy volumeSpy(&settings, &Settings::volumeChanged);
        QSignalSpy balanceSpy(&settings, &Settings::balanceChanged);
        settings.setVolume(0.35);
        settings.setVolume(0.35); // same value: no second signal
        QCOMPARE(volumeSpy.count(), 1);
        settings.setBalance(-0.5);
        QCOMPARE(balanceSpy.count(), 1);

        // Deferred: a drag does not write the file at every step, but it does once it settles.
        QVERIFY(!QFile::exists(pathIn(dir)));
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(pathIn(dir)), 3000);
        Settings reread(pathIn(dir));
        QCOMPARE(reread.volume(), 0.35);
        QCOMPARE(reread.balance(), -0.5);

        // Out of range is clamped, NaN is refused.
        settings.setVolume(9.0);
        QCOMPARE(settings.volume(), 1.0);
        settings.setBalance(-9.0);
        QCOMPARE(settings.balance(), -1.0);
        settings.setVolume(std::nan(""));
        QCOMPARE(settings.volume(), 1.0);
        settings.setVolume(0.6); // pending when the object goes away: the destructor writes it
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.volume(), 0.6);
    QCOMPARE(reloaded.balance(), -1.0);

    // A hand-edited file: numbers are clamped, anything else falls back to the default.
    writeFile(pathIn(dir), "[audio]\nvolume=7\nbalance=banana\n");
    Settings edited(pathIn(dir));
    QCOMPARE(edited.volume(), 1.0);
    QCOMPARE(edited.balance(), 0.0);
    writeFile(pathIn(dir), "[audio]\nvolume=-2\nbalance=nan\n");
    Settings odd(pathIn(dir));
    QCOMPARE(odd.volume(), 0.0);
    QCOMPARE(odd.balance(), 0.0);
}

void TestSettings::outputDeviceIsPersistedAndValidated() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QSignalSpy spy(&settings, &Settings::outputDeviceChanged);
        settings.setOutputDevice(QStringLiteral("null:"));
        settings.setOutputDevice(QStringLiteral("null:")); // same value: no second signal
        QCOMPARE(spy.count(), 1);

        // Anything that is not "<backend>:<hex>" is refused and changes nothing.
        for (const QString& bad :
             {QStringLiteral("../../dev/snd"), QStringLiteral("alsa:hw:0,0"),
              QStringLiteral("PULSE:00"), QStringLiteral("a b:00"), QStringLiteral("nocolon"),
              QStringLiteral("null:") + QString(1025, QLatin1Char('a'))}) {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid output device id"));
            settings.setOutputDevice(bad);
            QCOMPARE(settings.outputDevice(), QStringLiteral("null:"));
        }
        QCOMPARE(spy.count(), 1);

        settings.setOutputDevice({}); // back to the system default
        QCOMPARE(settings.outputDevice(), QString());
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.outputDevice(), QString());

    // A hand-edited file with a bad value falls back to the default, and says so.
    writeFile(pathIn(dir), "[audio]\noutputDevice=/dev/snd/pcmC0D0p\n");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid output device id"));
    Settings edited(pathIn(dir));
    QCOMPARE(edited.outputDevice(), QString());
}

void TestSettings::nothingIsWrittenUntilSomethingChanges() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        settings.setLanguage(QStringLiteral("system")); // already the default
        settings.setReduceTransparency(false);
    }
    QVERIFY(!QFile::exists(pathIn(dir)));
}

void TestSettings::changeNotifiesOnlyOnce() {
    QTemporaryDir dir;
    Settings settings(pathIn(dir));
    QSignalSpy language(&settings, &Settings::languageChanged);
    QSignalSpy transparency(&settings, &Settings::reduceTransparencyChanged);
    QSignalSpy skin(&settings, &Settings::skinChanged);

    settings.setLanguage(QStringLiteral("fr"));
    settings.setLanguage(QStringLiteral("fr"));
    settings.setReduceTransparency(true);
    settings.setReduceTransparency(true);
    settings.setSkin(QStringLiteral("pulse-light"));
    settings.setSkin(QStringLiteral("pulse-light"));

    QCOMPARE(language.count(), 1);
    QCOMPARE(transparency.count(), 1);
    QCOMPARE(skin.count(), 1);
}

void TestSettings::languageIsNormalised() {
    QTemporaryDir dir;
    Settings settings(pathIn(dir));

    settings.setLanguage(QStringLiteral("  FR-CA "));
    QCOMPARE(settings.language(), QStringLiteral("fr-ca"));

    settings.setLanguage(QString()); // empty means "follow the system"
    QCOMPARE(settings.language(), QStringLiteral("system"));
}

void TestSettings::invalidLanguageIsRejected() {
    QTemporaryDir dir;
    Settings settings(pathIn(dir));
    settings.setLanguage(QStringLiteral("fr"));
    QSignalSpy spy(&settings, &Settings::languageChanged);

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid language"));
    settings.setLanguage(QStringLiteral("../../etc"));

    QCOMPARE(settings.language(), QStringLiteral("fr"));
    QCOMPARE(spy.count(), 0);
}

void TestSettings::invalidSkinIdIsRejected_data() {
    QTest::addColumn<QString>("id");

    QTest::newRow("empty") << "";
    QTest::newRow("blank") << "   ";
    QTest::newRow("parent-dir") << "..";
    QTest::newRow("traversal") << "../secret";
    QTest::newRow("subdir") << "a/b";
    QTest::newRow("backslash") << "a\\b";
    QTest::newRow("absolute") << "/etc/passwd";
    QTest::newRow("leading-dot") << ".hidden";
    QTest::newRow("too-long") << QString(65, QLatin1Char('a'));
}

void TestSettings::invalidSkinIdIsRejected() {
    QFETCH(QString, id);
    QTemporaryDir dir;
    Settings settings(pathIn(dir));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid skin id"));
    settings.setSkin(id);

    QCOMPARE(settings.skin(), QStringLiteral("pulse-glass-dark"));
    QVERIFY(!Settings::isValidSkinId(id.trimmed()));
}

void TestSettings::shuffleAndRepeatArePersistedAndValidated() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QCOMPARE(settings.shuffle(), false);
        QCOMPARE(settings.repeat(), 0);
        QSignalSpy shuffleSpy(&settings, &Settings::shuffleChanged);
        QSignalSpy repeatSpy(&settings, &Settings::repeatChanged);
        settings.setShuffle(true);
        settings.setShuffle(true); // same value: no second signal
        settings.setRepeat(2);
        settings.setRepeat(2);
        QCOMPARE(shuffleSpy.count(), 1);
        QCOMPARE(repeatSpy.count(), 1);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid repeat mode"));
        settings.setRepeat(Settings::kRepeatModes); // refused
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid repeat mode"));
        settings.setRepeat(-1);
        QCOMPARE(settings.repeat(), 2);
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.shuffle(), true);
    QCOMPARE(reloaded.repeat(), 2);

    for (const char* bad : {"banana", "-1", "3", "99"}) {
        writeFile(pathIn(dir), QByteArray("[playlist]\nshuffle=maybe\nrepeat=") + bad + "\n");
        Settings garbage(pathIn(dir));
        QCOMPARE(garbage.shuffle(), false);
        QCOMPARE(garbage.repeat(), 0);
    }
}

void TestSettings::malformedFileFallsBackToDefaults() {
    QTemporaryDir dir;
    writeFile(pathIn(dir), "[interface]\n"
                           "language=../../etc/passwd\n"
                           "[appearance]\n"
                           "reduceTransparency=banana\n"
                           "skin=../escape\n"
                           "[audio]\n"
                           "outputDevice=../../dev/null\n");

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid language"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid skin id"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid output device id"));
    Settings settings(pathIn(dir));

    QCOMPARE(settings.language(), QStringLiteral("system"));
    QCOMPARE(settings.outputDevice(), QString());
    QCOMPARE(settings.reduceTransparency(), false);
    QCOMPARE(settings.skin(), QStringLiteral("pulse-glass-dark"));
}

void TestSettings::garbageFileDoesNotBreakAnything() {
    QTemporaryDir dir;
    writeFile(pathIn(dir), QByteArray("\x00\xff[[[=\n=\n\x01garbage", 18));

    // Whatever the parser makes of it (a warning is optional), no crash and every value is valid.
    {
        Settings settings(pathIn(dir));
        QVERIFY(Settings::isValidSkinId(settings.skin()));
        QVERIFY(!settings.language().isEmpty());

        // And it can still be used and saved.
        settings.setReduceTransparency(true);
        QCOMPARE(settings.reduceTransparency(), true);
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.reduceTransparency(), true);
}

void TestSettings::equalizerIsPersistedClampedAndValidated() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        // Off and flat on a fresh install.
        QCOMPARE(settings.equalizer(), pulse::settings::EqualizerState{});

        QSignalSpy spy(&settings, &Settings::equalizerChanged);
        pulse::settings::EqualizerState state;
        state.enabled = true;
        state.autoPreamp = true;
        state.preampDb = -3.5;
        state.bandsDb = {1, 2, 3, 4, 5, -1, -2, -3, 50, std::nan("")};
        settings.setEqualizer(state);
        QCOMPARE(spy.count(), 1);
        // Clamped to the engine's limit; NaN becomes flat.
        QCOMPARE(settings.equalizer().bandsDb[8], pulse::settings::kEqualizerMaxDb);
        QCOMPARE(settings.equalizer().bandsDb[9], 0.0);
        settings.setEqualizer(settings.equalizer()); // same again: nothing to announce
        QCOMPARE(spy.count(), 1);

        // Deferred, like the volume: nothing on disk yet.
        QVERIFY(!QFile::exists(pathIn(dir)));
        settings.flush();
        QVERIFY(QFile::exists(pathIn(dir)));
    }
    Settings reloaded(pathIn(dir));
    const auto loaded = reloaded.equalizer();
    QVERIFY(loaded.enabled);
    QVERIFY(loaded.autoPreamp);
    QCOMPARE(loaded.preampDb, -3.5);
    QCOMPARE(loaded.bandsDb[0], 1.0);
    QCOMPARE(loaded.bandsDb[7], -3.0);
    QCOMPARE(loaded.bandsDb[8], pulse::settings::kEqualizerMaxDb);

    // A hand-edited file: bad values fall back, good ones are kept.
    writeFile(
        pathIn(dir),
        "[equalizer]\nenabled=maybe\nauto=true\npreamp=abc\nband0=99\nband1=-4.5\nband2=nan\n");
    Settings edited(pathIn(dir));
    const auto fixed = edited.equalizer();
    QVERIFY(!fixed.enabled);
    QVERIFY(fixed.autoPreamp);
    QCOMPARE(fixed.preampDb, 0.0);
    QCOMPARE(fixed.bandsDb[0], pulse::settings::kEqualizerMaxDb);
    QCOMPARE(fixed.bandsDb[1], -4.5);
    QCOMPARE(fixed.bandsDb[2], 0.0);
}

void TestSettings::equalizerVisibilityIsPersisted() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(settings.equalizerVisible()); // shown on a fresh install
        QSignalSpy spy(&settings, &Settings::equalizerVisibleChanged);
        settings.setEqualizerVisible(false);
        settings.setEqualizerVisible(false);
        QCOMPARE(spy.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(!reloaded.equalizerVisible());
}

void TestSettings::playlistVisibilityIsPersisted() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(settings.playlistVisible()); // shown on a fresh install
        QSignalSpy spy(&settings, &Settings::playlistVisibleChanged);
        settings.setPlaylistVisible(false);
        settings.setPlaylistVisible(false);
        QCOMPARE(spy.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(!reloaded.playlistVisible());
}

void TestSettings::shadedModulesArePersisted() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.equalizerShaded()); // rolled out on a fresh install
        QVERIFY(!settings.playlistShaded());
        QSignalSpy equalizerSpy(&settings, &Settings::equalizerShadedChanged);
        QSignalSpy playlistSpy(&settings, &Settings::playlistShadedChanged);
        settings.setEqualizerShaded(true);
        settings.setEqualizerShaded(true);
        settings.setPlaylistShaded(true);
        QCOMPARE(equalizerSpy.count(), 1);
        QCOMPARE(playlistSpy.count(), 1);
        // Shading is independent of visibility: a hidden module keeps its state.
        settings.setPlaylistVisible(false);
        QVERIFY(settings.playlistShaded());
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.equalizerShaded());
    QVERIFY(reloaded.playlistShaded());
    QVERIFY(!reloaded.playlistVisible());
}

void TestSettings::libraryModuleIsHiddenByDefaultAndRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.libraryVisible()); // empty until a folder is added: not in the way
        QVERIFY(!settings.libraryShaded());
        QSignalSpy visible(&settings, &Settings::libraryVisibleChanged);
        QSignalSpy shaded(&settings, &Settings::libraryShadedChanged);
        settings.setLibraryVisible(true);
        settings.setLibraryVisible(true);
        settings.setLibraryShaded(true);
        QCOMPARE(visible.count(), 1);
        QCOMPARE(shaded.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.libraryVisible());
    QVERIFY(reloaded.libraryShaded());

    // Rubbish in the file reads as the default.
    QTemporaryDir other;
    writeFile(other.filePath(QStringLiteral("pulse.ini")),
              "[layout]\nlibraryVisible=maybe\nlibraryShaded=2\n");
    Settings broken(pathIn(other));
    QVERIFY(!broken.libraryVisible());
    QVERIFY(!broken.libraryShaded());
}

void TestSettings::libraryWatchingIsOnByDefaultAndRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(settings.libraryWatch());
        QSignalSpy changed(&settings, &Settings::libraryWatchChanged);
        settings.setLibraryWatch(true); // no change: no signal
        QCOMPARE(changed.count(), 0);
        settings.setLibraryWatch(false);
        QCOMPARE(changed.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(!reloaded.libraryWatch());

    QTemporaryDir other;
    writeFile(other.filePath(QStringLiteral("pulse.ini")), "[library]\nwatch=perhaps\n");
    Settings broken(pathIn(other));
    QVERIFY(broken.libraryWatch()); // rubbish reads as the default
}

void TestSettings::trayOptionsAreRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(settings.trayIcon());     // the icon is there by default…
        QVERIFY(!settings.closeToTray()); // …but closing the window still quits
        QSignalSpy icon(&settings, &Settings::trayIconChanged);
        QSignalSpy close(&settings, &Settings::closeToTrayChanged);
        settings.setTrayIcon(true); // no change: no signal
        settings.setCloseToTray(false);
        QCOMPARE(icon.count(), 0);
        QCOMPARE(close.count(), 0);
        settings.setTrayIcon(false);
        settings.setCloseToTray(true);
        QCOMPARE(icon.count(), 1);
        QCOMPARE(close.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(!reloaded.trayIcon());
    QVERIFY(reloaded.closeToTray());

    // Rubbish reads as the defaults (a value that is not a plain true / false).
    QTemporaryDir other;
    writeFile(other.filePath(QStringLiteral("pulse.ini")),
              "[tray]\nicon=perhaps\ncloseToTray=1x\n");
    Settings broken(pathIn(other));
    QVERIFY(broken.trayIcon());
    QVERIFY(!broken.closeToTray());
}

void TestSettings::reduceMotionIsOffByDefaultAndRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QCOMPARE(settings.reduceMotion(), false);
        QSignalSpy spy(&settings, &Settings::reduceMotionChanged);
        settings.setReduceMotion(true);
        settings.setReduceMotion(true);
        QCOMPARE(spy.count(), 1);
    }
    QCOMPARE(Settings(pathIn(dir)).reduceMotion(), true);
}

void TestSettings::interfaceScaleIsValidatedAndRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QCOMPARE(settings.interfaceScale(), 100);
        QSignalSpy spy(&settings, &Settings::interfaceScaleChanged);
        settings.setInterfaceScale(150);
        settings.setInterfaceScale(150);
        QCOMPARE(spy.count(), 1);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid interface size"));
        settings.setInterfaceScale(133);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid interface size"));
        settings.setInterfaceScale(0);
        QCOMPARE(settings.interfaceScale(), 150);
    }
    QCOMPARE(Settings(pathIn(dir)).interfaceScale(), 150);

    writeFile(pathIn(dir), "[appearance]\ninterfaceScale=9000\n");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid interface size"));
    QCOMPARE(Settings(pathIn(dir)).interfaceScale(), 100);
}

void TestSettings::savedInterfaceScaleIsReadWithoutSettings() {
    QTemporaryDir dir;
    // No file, a file without the key, a wrong value, a good one.
    QCOMPARE(Settings::savedInterfaceScale(pathIn(dir)), 100);
    writeFile(pathIn(dir), "[appearance]\nskin=pulse-neon\n");
    QCOMPARE(Settings::savedInterfaceScale(pathIn(dir)), 100);
    writeFile(pathIn(dir), "[appearance]\ninterfaceScale=banana\n");
    QCOMPARE(Settings::savedInterfaceScale(pathIn(dir)), 100);
    writeFile(pathIn(dir), "[appearance]\ninterfaceScale=175\n");
    QCOMPARE(Settings::savedInterfaceScale(pathIn(dir)), 175);
    // Reading never creates or changes anything.
    const QString other = dir.filePath(QStringLiteral("absent.ini"));
    QCOMPARE(Settings::savedInterfaceScale(other), 100);
    QVERIFY(!QFileInfo::exists(other));
}

void TestSettings::trackNotificationsAreOffByDefaultAndRemembered() {
    // A program that speaks to the desktop unasked is a surprise (ADR-0048): off until the user
    // says yes.
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.trackNotifications());
        QSignalSpy spy(&settings, &Settings::trackNotificationsChanged);
        settings.setTrackNotifications(false); // no change: no signal
        QCOMPARE(spy.count(), 0);
        settings.setTrackNotifications(true);
        QCOMPARE(spy.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.trackNotifications());

    QTemporaryDir other;
    writeFile(other.filePath(QStringLiteral("pulse.ini")), "[notifications]\ntrackChange=maybe\n");
    Settings broken(pathIn(other));
    QVERIFY(!broken.trackNotifications());
}

void TestSettings::onlineLookupIsOffByDefaultAndRemembered() {
    // Nothing goes to the Internet unless the user said so (ADR-0043): off on a fresh installation,
    // each service on its own, and whatever else is in the file reads as "off".
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.onlineLyrics());
        QVERIFY(!settings.onlineCovers());
        QSignalSpy lyrics(&settings, &Settings::onlineLyricsChanged);
        QSignalSpy covers(&settings, &Settings::onlineCoversChanged);
        settings.setOnlineLyrics(false); // no change: no signal
        QCOMPARE(lyrics.count(), 0);
        settings.setOnlineLyrics(true);
        QCOMPARE(lyrics.count(), 1);
        QCOMPARE(covers.count(), 0); // the other one is its own choice
        QVERIFY(!settings.onlineCovers());
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.onlineLyrics());
    QVERIFY(!reloaded.onlineCovers());
    reloaded.setOnlineLyrics(false);
    reloaded.setOnlineCovers(true);
    Settings again(pathIn(dir));
    QVERIFY(!again.onlineLyrics());
    QVERIFY(again.onlineCovers());

    for (const char* rubbish : {"perhaps", "", "yes please", "2", "TRUE ", "on"}) {
        QTemporaryDir other;
        writeFile(other.filePath(QStringLiteral("pulse.ini")),
                  QByteArray("[online]\nlyrics=") + rubbish + "\ncovers=" + rubbish + "\n");
        Settings broken(pathIn(other));
        if (QByteArray(rubbish) != "TRUE ") { // (a stray space around a real "true" is forgiven)
            QVERIFY2(!broken.onlineLyrics(), rubbish);
            QVERIFY2(!broken.onlineCovers(), rubbish);
        }
    }
}

void TestSettings::albumArtModuleIsHiddenByDefaultAndRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.albumArtVisible()); // the stack is tall enough already
        QVERIFY(!settings.albumArtShaded());
        QSignalSpy visible(&settings, &Settings::albumArtVisibleChanged);
        QSignalSpy shaded(&settings, &Settings::albumArtShadedChanged);
        settings.setAlbumArtVisible(true);
        settings.setAlbumArtVisible(true);
        settings.setAlbumArtShaded(true);
        QCOMPARE(visible.count(), 1);
        QCOMPARE(shaded.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.albumArtVisible());
    QVERIFY(reloaded.albumArtShaded());

    QTemporaryDir other;
    writeFile(other.filePath(QStringLiteral("pulse.ini")),
              "[layout]\nalbumArtVisible=maybe\nalbumArtShaded=2\n");
    Settings broken(pathIn(other));
    QVERIFY(!broken.albumArtVisible());
    QVERIFY(!broken.albumArtShaded());
}

void TestSettings::lyricsModuleIsHiddenByDefaultAndRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.lyricsVisible());
        QVERIFY(!settings.lyricsShaded());
        QSignalSpy visible(&settings, &Settings::lyricsVisibleChanged);
        QSignalSpy shaded(&settings, &Settings::lyricsShadedChanged);
        settings.setLyricsVisible(true);
        settings.setLyricsVisible(true);
        settings.setLyricsShaded(true);
        QCOMPARE(visible.count(), 1);
        QCOMPARE(shaded.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.lyricsVisible());
    QVERIFY(reloaded.lyricsShaded());

    QTemporaryDir other;
    writeFile(other.filePath(QStringLiteral("pulse.ini")),
              "[layout]\nlyricsVisible=maybe\nlyricsShaded=2\n");
    Settings broken(pathIn(other));
    QVERIFY(!broken.lyricsVisible());
    QVERIFY(!broken.lyricsShaded());
}

void TestSettings::bigClockAndWaveformAreHiddenByDefaultAndRemembered() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.bigClockVisible()); // the stack is tall enough already
        QVERIFY(!settings.bigClockShaded());
        QVERIFY(!settings.waveformVisible());
        QVERIFY(!settings.waveformShaded());
        QSignalSpy clockVisible(&settings, &Settings::bigClockVisibleChanged);
        QSignalSpy clockShaded(&settings, &Settings::bigClockShadedChanged);
        QSignalSpy waveVisible(&settings, &Settings::waveformVisibleChanged);
        QSignalSpy waveShaded(&settings, &Settings::waveformShadedChanged);
        settings.setBigClockVisible(true);
        settings.setBigClockVisible(true); // unchanged: no signal
        settings.setBigClockShaded(true);
        settings.setWaveformVisible(true);
        settings.setWaveformShaded(true);
        QCOMPARE(clockVisible.count(), 1);
        QCOMPARE(clockShaded.count(), 1);
        QCOMPARE(waveVisible.count(), 1);
        QCOMPARE(waveShaded.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.bigClockVisible());
    QVERIFY(reloaded.bigClockShaded());
    QVERIFY(reloaded.waveformVisible());
    QVERIFY(reloaded.waveformShaded());

    // A hand-edited file cannot turn them on by accident: anything but a clear "true" is off.
    QTemporaryDir other;
    writeFile(other.filePath(QStringLiteral("pulse.ini")),
              "[layout]\nbigClockVisible=maybe\nbigClockShaded=2\nwaveformVisible=\nwaveformShaded="
              "yes please\n");
    Settings broken(pathIn(other));
    QVERIFY(!broken.bigClockVisible());
    QVERIFY(!broken.bigClockShaded());
    QVERIFY(!broken.waveformVisible());
    QVERIFY(!broken.waveformShaded());
}

void TestSettings::moduleOrderIsPersisted() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QCOMPARE(settings.moduleOrder(),
                 (QStringList{"equalizer", "playlist", "library", "albumart", "lyrics", "bigclock",
                              "waveform"})); // fresh install
        QSignalSpy spy(&settings, &Settings::moduleOrderChanged);
        settings.setModuleOrder({"lyrics", "albumart", "library", "playlist", "equalizer"});
        settings.setModuleOrder({"lyrics", "albumart", "library", "playlist", "equalizer"});
        QCOMPARE(spy.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.moduleOrder(), (QStringList{"lyrics", "albumart", "library", "playlist",
                                                  "equalizer", "bigclock", "waveform"}));
}

void TestSettings::moduleOrderIsAlwaysValid() {
    // Unknown and repeated ids are dropped, missing ones come last in the default order.
    const QStringList standard{"equalizer", "playlist", "library", "albumart",
                               "lyrics",    "bigclock", "waveform"};
    QCOMPARE(Settings::sanitizedModuleOrder({}), standard);
    QCOMPARE(Settings::sanitizedModuleOrder({"playlist"}),
             (QStringList{"playlist", "equalizer", "library", "albumart", "lyrics", "bigclock",
                          "waveform"}));
    QCOMPARE(Settings::sanitizedModuleOrder({"x", "playlist", "playlist", "equalizer", "y"}),
             (QStringList{"playlist", "equalizer", "library", "albumart", "lyrics", "bigclock",
                          "waveform"}));
    QCOMPARE(Settings::sanitizedModuleOrder({"Playlist"}), standard);
    // A file written before the library existed knows two modules, one written before the album art
    // three, before the lyrics four: the new ones go last.
    QCOMPARE(Settings::sanitizedModuleOrder({"playlist", "equalizer"}),
             (QStringList{"playlist", "equalizer", "library", "albumart", "lyrics", "bigclock",
                          "waveform"}));
    QCOMPARE(Settings::sanitizedModuleOrder({"library", "playlist", "equalizer"}),
             (QStringList{"library", "playlist", "equalizer", "albumart", "lyrics", "bigclock",
                          "waveform"}));
    QCOMPARE(Settings::sanitizedModuleOrder({"library", "playlist", "equalizer", "albumart"}),
             (QStringList{"library", "playlist", "equalizer", "albumart", "lyrics", "bigclock",
                          "waveform"}));

    // A file written before the big clock and the waveform seeker knows five: the new ones go last.
    QCOMPARE(
        Settings::sanitizedModuleOrder({"library", "playlist", "equalizer", "albumart", "lyrics"}),
        (QStringList{"library", "playlist", "equalizer", "albumart", "lyrics", "bigclock",
                     "waveform"}));
    QCOMPARE(Settings::sanitizedModuleOrder({"waveform", "bigclock"}),
             (QStringList{"waveform", "bigclock", "equalizer", "playlist", "library", "albumart",
                          "lyrics"}));

    // A hand-edited file cannot break the order either.
    QTemporaryDir dir;
    writeFile(dir.filePath(QStringLiteral("pulse.ini")),
              "[layout]\nmoduleOrder=playlist, bogus, playlist\n");
    Settings settings(pathIn(dir));
    QCOMPARE(settings.moduleOrder(), (QStringList{"playlist", "equalizer", "library", "albumart",
                                                  "lyrics", "bigclock", "waveform"}));
    settings.setModuleOrder({"nonsense"});
    QCOMPARE(settings.moduleOrder(), standard);
}

void TestSettings::layoutModeIsPersistedAndValidated() {
    QTemporaryDir dir;
    {
        Settings settings(pathIn(dir));
        QCOMPARE(settings.layoutMode(), QStringLiteral("stacked")); // fresh install
        QSignalSpy spy(&settings, &Settings::layoutModeChanged);
        settings.setLayoutMode(QStringLiteral("mini"));
        settings.setLayoutMode(QStringLiteral("mini"));
        QCOMPARE(spy.count(), 1);
        settings.setLayoutMode(QStringLiteral("floating")); // refused
        settings.setLayoutMode(QString());
        QCOMPARE(settings.layoutMode(), QStringLiteral("mini"));
        QCOMPARE(spy.count(), 1);
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.layoutMode(), QStringLiteral("mini"));

    QTemporaryDir other;
    writeFile(pathIn(other), "[layout]\nmode=hologram\n");
    QCOMPARE(Settings(pathIn(other)).layoutMode(), QStringLiteral("stacked"));
    writeFile(pathIn(other), "[layout]\nmode= Mini \n");
    QCOMPARE(Settings(pathIn(other)).layoutMode(), QStringLiteral("mini"));
}

void TestSettings::oldModuleKeysAreStillReadAndMovedToTheLayout() {
    // A file written before 6.3 keeps its choices...
    QTemporaryDir dir;
    writeFile(pathIn(dir), "[equalizer]\nvisible=false\nshaded=true\n"
                           "[playlist]\nvisible=false\nshaded=true\n");
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.equalizerVisible());
        QVERIFY(settings.equalizerShaded());
        QVERIFY(!settings.playlistVisible());
        QVERIFY(settings.playlistShaded());
        // ...and the new key wins over the old one once something is written.
        settings.setEqualizerVisible(true);
    }
    QSettings raw(pathIn(dir), QSettings::IniFormat);
    QVERIFY(!raw.contains(QStringLiteral("equalizer/visible")));
    QVERIFY(raw.contains(QStringLiteral("layout/equalizerVisible")));
    Settings reloaded(pathIn(dir));
    QVERIFY(reloaded.equalizerVisible());
    QVERIFY(reloaded.equalizerShaded()); // still the old key, not yet rewritten
    QVERIFY(!reloaded.playlistVisible());

    // A new key beats an old one left behind.
    QTemporaryDir both;
    writeFile(pathIn(both), "[equalizer]\nvisible=false\n[layout]\nequalizerVisible=true\n");
    QVERIFY(Settings(pathIn(both)).equalizerVisible());
}

void TestSettings::windowPlacementIsPersistedPerMode() {
    using pulse::settings::WindowPlacement;
    QTemporaryDir dir;
    const WindowPlacement stacked{QStringLiteral("DP-1"), QPoint(-300, 40), QSize(520, 900)};
    const WindowPlacement mini{QStringLiteral("HDMI-1"), std::nullopt, QSize(400, 84)};
    {
        Settings settings(pathIn(dir));
        QVERIFY(!settings.windowPlacement(QStringLiteral("stacked")).size.isValid());
        settings.setWindowPlacement(QStringLiteral("stacked"), stacked);
        settings.setWindowPlacement(QStringLiteral("mini"), mini);
        QCOMPARE(settings.windowPlacement(QStringLiteral("stacked")), stacked);
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.windowPlacement(QStringLiteral("stacked")), stacked);
    QCOMPARE(reloaded.windowPlacement(QStringLiteral("mini")), mini); // no position kept
    // A position can be forgotten again (the window is now on a platform that cannot tell it).
    reloaded.setWindowPlacement(QStringLiteral("stacked"),
                                {QStringLiteral("DP-1"), std::nullopt, QSize(520, 900)});
    QVERIFY(!reloaded.windowPlacement(QStringLiteral("stacked")).offset.has_value());
    // Unknown modes and a placement without a size are ignored.
    reloaded.setWindowPlacement(QStringLiteral("floating"), stacked);
    QVERIFY(!reloaded.windowPlacement(QStringLiteral("floating")).size.isValid());
    reloaded.setWindowPlacement(QStringLiteral("mini"), WindowPlacement{});
    QCOMPARE(reloaded.windowPlacement(QStringLiteral("mini")), mini);
}

void TestSettings::windowPlacementReadsGarbageAsNeverSaved() {
    QTemporaryDir dir;
    writeFile(pathIn(dir), "[window_stacked]\nwidth=banana\nheight=700\nx=12\ny=oops\nscreen=DP-2\n"
                           "[window_mini]\nwidth=-5\nheight=84\n"
                           "[window_floating]\nwidth=400\nheight=400\n");
    Settings settings(pathIn(dir));
    const auto stacked = settings.windowPlacement(QStringLiteral("stacked"));
    QVERIFY(!stacked.size.isValid()); // one of the two numbers is not a number
    QVERIFY(!stacked.offset.has_value());
    QCOMPARE(stacked.screen, QStringLiteral("DP-2"));
    QVERIFY(!settings.windowPlacement(QStringLiteral("mini")).size.isValid());
    QVERIFY(!settings.windowPlacement(QStringLiteral("floating")).size.isValid());

    writeFile(pathIn(dir), "[window_stacked]\nwidth=99999999\nheight=700\nx=99999999\ny=3\n");
    QVERIFY(!Settings(pathIn(dir)).windowPlacement(QStringLiteral("stacked")).size.isValid());
}

void TestSettings::detachedModeAndTheModuleWindowsAreRemembered() {
    using pulse::settings::WindowPlacement;
    QCOMPARE(Settings::layoutModes(), (QStringList{"stacked", "mini", "detached"}));
    QCOMPARE(Settings::placementKeys(),
             (QStringList{"stacked", "mini", "detached", "equalizer", "playlist", "library",
                          "albumart", "lyrics", "bigclock", "waveform"}));

    QTemporaryDir dir;
    const WindowPlacement player{QStringLiteral("DP-1"), QPoint(40, 30), QSize(520, 600)};
    const WindowPlacement equalizer{QStringLiteral("DP-1"), QPoint(40, 630), QSize(520, 226)};
    const WindowPlacement playlist{QStringLiteral("HDMI-1"), QPoint(-700, 90), QSize(480, 520)};
    {
        Settings settings(pathIn(dir));
        settings.setLayoutMode(QStringLiteral("detached"));
        // The player's window is the "detached" one; each module has a window of its own.
        settings.setWindowPlacement(QStringLiteral("detached"), player);
        settings.setWindowPlacement(QStringLiteral("equalizer"), equalizer);
        settings.setWindowPlacement(QStringLiteral("playlist"), playlist);
        // The stacked layout's own placement is not touched.
        QVERIFY(!settings.windowPlacement(QStringLiteral("stacked")).size.isValid());
    }
    Settings reloaded(pathIn(dir));
    QCOMPARE(reloaded.layoutMode(), QStringLiteral("detached"));
    QCOMPARE(reloaded.windowPlacement(QStringLiteral("detached")), player);
    QCOMPARE(reloaded.windowPlacement(QStringLiteral("equalizer")), equalizer);
    QCOMPARE(reloaded.windowPlacement(QStringLiteral("playlist")), playlist);
    QSettings raw(pathIn(dir), QSettings::IniFormat);
    QVERIFY(raw.contains(QStringLiteral("window_equalizer/width")));
    QVERIFY(raw.contains(QStringLiteral("window_playlist/screen")));
}

void TestSettings::unreadableLocationKeepsWorkingInMemory() {
    // The parent "directory" is a regular file: the INI file can never be created.
    QTemporaryDir dir;
    writeFile(dir.filePath(QStringLiteral("blocker")), "x");
    Settings settings(dir.filePath(QStringLiteral("blocker/pulse.ini")));
    QSignalSpy spy(&settings, &Settings::reduceTransparencyChanged);

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot write"));
    settings.setReduceTransparency(true);

    // The value is kept for the session and the failure is reported only once.
    QCOMPARE(settings.reduceTransparency(), true);
    QCOMPARE(spy.count(), 1);
    settings.setReduceTransparency(false);
    QCOMPARE(settings.reduceTransparency(), false);
}

void TestSettings::defaultFilePathIsAnIniFile() {
    const QString path = Settings::defaultFilePath();
    QVERIFY(path.endsWith(QStringLiteral("/PULSE/pulse.ini")) ||
            path.endsWith(QStringLiteral("\\PULSE\\pulse.ini")));
}

QTEST_MAIN(TestSettings)
#include "test_settings.moc"
