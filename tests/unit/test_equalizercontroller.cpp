#include "audio/AudioEngine.h"
#include "audio/Equalizer.h"
#include "settings/EqualizerPresets.h"
#include "ui/EqualizerController.h"
#include "ui/PlayerController.h"

#include <QSignalSpy>
#include <QtTest>

#include <cmath>
#include <memory>

using pulse::audio::Equalizer;
using pulse::audio::EqualizerSettings;
using pulse::settings::UserPresetStore;
using pulse::ui::EqualizerController;
using pulse::ui::PlayerController;

namespace {

std::unique_ptr<PlayerController> makePlayer() {
    pulse::audio::EngineOptions options;
    options.useNullBackend = true;
    return std::make_unique<PlayerController>(std::make_unique<pulse::audio::AudioEngine>(options));
}

} // namespace

class TestEqualizerController : public QObject {
    Q_OBJECT

private slots:
    void startsFlatAndOff();
    void bandsReachTheEngine();
    void gainsAreRoundedAndLimited();
    void invalidInputIsIgnored();
    void switchesReachTheEngine();
    void resetFlattensButKeepsSwitches();
    void changeIsNotifiedOnce();
    void curveMatchesTheDsp();
    void curveIsFlatWhenFlat();
    void autoPreampCancelsTheLoudestBoost();
    void autoPreampStopsAtTheEnginesLimit();
    void autoPreampKeepsTheUsersPreamp();
    void autoPreampLeavesCutsAlone();
    void restoreAppliesEverythingAtOnce();
    void restoreToleratesShortAndBadLists();
    void frequenciesAreTheEnginesBands();
    void builtInPresetSetsTheGainsAndSwitchesOn();
    void unknownPresetsAreRefused();
    void presetsLeaveAutoAndTheSwitchAlone();
    void presetIsNotifiedAndSavedOnce();
    void currentPresetFollowsTheGains();
    void everyBuiltInPresetFitsAutoAndTheSliders();
    void userPresetRoundTrip();
    void savingKeepsTheCurrentPresetSticky();
    void deletingAUserPreset();
    void presetNameChecks();
    void withoutAStoreUserPresetsFail();
};

void TestEqualizerController::startsFlatAndOff() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QVERIFY(!eq.enabled());
    QVERIFY(!eq.autoPreamp());
    QCOMPARE(eq.preamp(), 0.0);
    QCOMPARE(eq.effectivePreamp(), 0.0);
    QCOMPARE(eq.bands().size(), 10);
    for (const double gain : eq.bands()) {
        QCOMPARE(gain, 0.0);
    }
    QCOMPARE(player->engine().equalizer(), EqualizerSettings{});
}

void TestEqualizerController::bandsReachTheEngine() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setBand(0, 6.0);
    eq.setBand(9, -3.5);
    eq.setPreamp(-2.0);
    const EqualizerSettings sent = player->engine().equalizer();
    QCOMPARE(sent.bandsDb[0], 6.0F);
    QCOMPARE(sent.bandsDb[9], -3.5F);
    QCOMPARE(sent.bandsDb[4], 0.0F);
    QCOMPARE(sent.preampDb, -2.0F);
    QCOMPARE(eq.bands().at(0), 6.0);
    QCOMPARE(eq.preamp(), -2.0);
}

void TestEqualizerController::gainsAreRoundedAndLimited() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setBand(1, 3.14159);
    QCOMPARE(eq.bands().at(1), 3.1);
    eq.setBand(2, 99.0);
    QCOMPARE(eq.bands().at(2), 12.0);
    eq.setBand(3, -99.0);
    QCOMPARE(eq.bands().at(3), -12.0);
    eq.setPreamp(40.0);
    QCOMPARE(eq.preamp(), 12.0);
    eq.setPreamp(-40.0);
    QCOMPARE(eq.preamp(), -12.0);
}

void TestEqualizerController::invalidInputIsIgnored() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QSignalSpy spy(&eq, &EqualizerController::changed);
    eq.setBand(-1, 3.0);
    eq.setBand(10, 3.0);
    eq.setBand(0, std::nan(""));
    eq.setPreamp(std::nan(""));
    QCOMPARE(spy.count(), 0);
    for (const double gain : eq.bands()) {
        QCOMPARE(gain, 0.0);
    }
}

void TestEqualizerController::switchesReachTheEngine() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setBand(4, 5.0);
    QVERIFY(!player->engine().equalizer().enabled);
    eq.setEnabled(true);
    QVERIFY(player->engine().equalizer().enabled);
    // Switching off keeps the gains (the engine ignores them while disabled).
    eq.setEnabled(false);
    QVERIFY(!player->engine().equalizer().enabled);
    QCOMPARE(player->engine().equalizer().bandsDb[4], 5.0F);
}

void TestEqualizerController::resetFlattensButKeepsSwitches() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setEnabled(true);
    eq.setAutoPreamp(true);
    eq.setBand(2, 7.0);
    eq.setPreamp(-4.0);
    eq.reset();
    for (const double gain : eq.bands()) {
        QCOMPARE(gain, 0.0);
    }
    QCOMPARE(eq.preamp(), 0.0);
    QVERIFY(eq.enabled());
    QVERIFY(eq.autoPreamp());
    QCOMPARE(player->engine().equalizer().bandsDb[2], 0.0F);
    QCOMPARE(eq.effectivePreamp(), 0.0);

    // Already flat: nothing to announce.
    QSignalSpy spy(&eq, &EqualizerController::changed);
    eq.reset();
    QCOMPARE(spy.count(), 0);
}

void TestEqualizerController::changeIsNotifiedOnce() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QSignalSpy changed(&eq, &EqualizerController::changed);
    QSignalSpy bands(&eq, &EqualizerController::bandsChanged);
    QSignalSpy curve(&eq, &EqualizerController::curveChanged);
    eq.setBand(5, 4.0);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(bands.count(), 1);
    QCOMPARE(curve.count(), 1);
    eq.setBand(5, 4.0); // same value
    QCOMPARE(changed.count(), 1);
    eq.setEnabled(true);
    eq.setEnabled(true);
    QCOMPARE(changed.count(), 2);
}

void TestEqualizerController::curveMatchesTheDsp() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setBand(4, 9.0); // 1 kHz
    eq.setBand(6, -6.0);
    eq.setPreamp(-1.5);
    const QList<double> curve = eq.curve();
    QCOMPARE(curve.size(), 10 * EqualizerController::curveSamplesPerBand() + 1);

    // The sample on a band's own column is the response at that band's centre frequency. The preamp
    // is not part of the curve.
    EqualizerSettings settings = player->engine().equalizer();
    settings.preampDb = 0.0F;
    int rate = player->engine().sampleRate();
    if (rate <= 0) {
        rate = 48000;
    }
    for (int band = 0; band < 10; ++band) {
        const int k = band * EqualizerController::curveSamplesPerBand() +
                      EqualizerController::curveSamplesPerBand() / 2;
        const double hz = pulse::audio::kEqualizerCentresHz[static_cast<std::size_t>(band)];
        QVERIFY2(std::abs(curve.at(k) - Equalizer::responseDb(settings, hz, rate)) < 1e-9,
                 qPrintable(QString::number(band)));
    }
    // And it shows the boost: 1 kHz is near +9 dB, 6 kHz near -6.
    QVERIFY(curve.at(4 * 8 + 4) > 8.0);
    QVERIFY(curve.at(6 * 8 + 4) < -5.0);
}

void TestEqualizerController::curveIsFlatWhenFlat() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    for (const double db : eq.curve()) {
        QVERIFY(std::abs(db) < 1e-9);
    }
}

void TestEqualizerController::autoPreampCancelsTheLoudestBoost() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    for (int band = 3; band <= 6; ++band) {
        eq.setBand(band, 9.0);
    }
    // Neighbouring bands overlap, so the peak is higher than any single gain.
    const double peak = eq.peakBoostDb();
    QVERIFY(peak > 9.0);
    QVERIFY(peak < 20.0);
    eq.setAutoPreamp(true);
    QVERIFY(std::abs(eq.effectivePreamp() + peak) < 0.01);
    QCOMPARE(static_cast<double>(player->engine().equalizer().preampDb),
             static_cast<double>(static_cast<float>(-peak)));
    // The curve is the bands alone, so AUTO does not move it...
    QVERIFY(eq.curve().at(4 * 8 + 4) > 8.0);
    // ...but together with the preamp the response stays at or under 0 dB.
    EqualizerSettings sent = player->engine().equalizer();
    for (double hz = 20.0; hz < 20000.0; hz *= 1.05) {
        QVERIFY2(Equalizer::responseDb(sent, hz, 48000) < 0.05, qPrintable(QString::number(hz)));
    }
    eq.setAutoPreamp(false);
    QCOMPARE(eq.effectivePreamp(), 0.0);
}

void TestEqualizerController::autoPreampStopsAtTheEnginesLimit() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    for (int band = 0; band < 10; ++band) {
        eq.setBand(band, 12.0);
    }
    // About +21 dB near 600 Hz (ADR-0021), more than the preamp can take off.
    QVERIFY(eq.peakBoostDb() > 20.0);
    eq.setAutoPreamp(true);
    QCOMPARE(eq.effectivePreamp(), -20.0);
}

void TestEqualizerController::autoPreampKeepsTheUsersPreamp() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setPreamp(-3.0);
    eq.setBand(4, 6.0);
    eq.setAutoPreamp(true);
    QVERIFY(eq.effectivePreamp() < -5.0);
    QCOMPARE(eq.preamp(), -3.0); // untouched, and back as soon as AUTO is off
    eq.setAutoPreamp(false);
    QCOMPARE(eq.effectivePreamp(), -3.0);
}

void TestEqualizerController::autoPreampLeavesCutsAlone() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setAutoPreamp(true);
    eq.setBand(2, -8.0);
    QCOMPARE(eq.peakBoostDb(), 0.0);
    QCOMPARE(eq.effectivePreamp(), 0.0);
    // And it follows the bands as they move.
    eq.setBand(7, 4.0);
    QVERIFY(eq.effectivePreamp() < -3.0);
    eq.setBand(7, 0.0);
    QCOMPARE(eq.effectivePreamp(), 0.0);
}

void TestEqualizerController::restoreAppliesEverythingAtOnce() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QSignalSpy changed(&eq, &EqualizerController::changed);
    eq.restore(true, false, -2.0, {1, 2, 3, 4, 5, -1, -2, -3, -4, -5});
    QCOMPARE(changed.count(), 1);
    QVERIFY(eq.enabled());
    QCOMPARE(eq.preamp(), -2.0);
    QCOMPARE(eq.bands().at(4), 5.0);
    QCOMPARE(eq.bands().at(9), -5.0);
    const EqualizerSettings sent = player->engine().equalizer();
    QVERIFY(sent.enabled);
    QCOMPARE(sent.preampDb, -2.0F);
    QCOMPARE(sent.bandsDb[0], 1.0F);
}

void TestEqualizerController::restoreToleratesShortAndBadLists() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.restore(false, false, std::nan(""), {30.0, std::nan(""), -30.0});
    QCOMPARE(eq.preamp(), 0.0);
    QCOMPARE(eq.bands().size(), 10);
    QCOMPARE(eq.bands().at(0), 12.0);
    QCOMPARE(eq.bands().at(1), 0.0);
    QCOMPARE(eq.bands().at(2), -12.0);
    QCOMPARE(eq.bands().at(9), 0.0);
}

void TestEqualizerController::frequenciesAreTheEnginesBands() {
    const QList<double> frequencies = EqualizerController::frequencies();
    QCOMPARE(frequencies.size(), 10);
    QCOMPARE(frequencies.first(), 60.0);
    QCOMPARE(frequencies.last(), 16000.0);
    QCOMPARE(EqualizerController::rangeDb(), 12.0);
}

void TestEqualizerController::builtInPresetSetsTheGainsAndSwitchesOn() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QVERIFY(!eq.enabled());
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("bass")));
    const auto expected = *pulse::settings::builtInEqualizerPreset(QStringLiteral("bass"));
    QVERIFY(eq.enabled());
    for (int i = 0; i < 10; ++i) {
        QCOMPARE(eq.bands().at(i), expected.bandsDb[static_cast<std::size_t>(i)]);
    }
    const EqualizerSettings sent = player->engine().equalizer();
    QVERIFY(sent.enabled);
    QCOMPARE(sent.bandsDb[0], static_cast<float>(expected.bandsDb[0]));
    QCOMPARE(sent.bandsDb[9], static_cast<float>(expected.bandsDb[9]));
    // The curve moved with it.
    QVERIFY(eq.curve().first() > 3.0);
}

void TestEqualizerController::unknownPresetsAreRefused() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QSignalSpy changed(&eq, &EqualizerController::changed);
    QVERIFY(!eq.applyBuiltInPreset(QStringLiteral("nope")));
    QVERIFY(!eq.applyBuiltInPreset(QString()));
    QVERIFY(!eq.applyUserPreset(QStringLiteral("nope")));
    QCOMPARE(changed.count(), 0);
    QVERIFY(!eq.enabled());
}

void TestEqualizerController::presetsLeaveAutoAndTheSwitchAlone() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setAutoPreamp(true);
    eq.setEnabled(true);
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("rock")));
    QVERIFY(eq.autoPreamp());
    QVERIFY(eq.enabled());
    // AUTO works on the preset's bands.
    QVERIFY(eq.effectivePreamp() < -2.0);
    QCOMPARE(eq.preamp(), 0.0);
    // Flat is a preset like any other: it also switches on.
    eq.setEnabled(false);
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("flat")));
    QVERIFY(eq.enabled());
    QCOMPARE(eq.effectivePreamp(), 0.0);
}

void TestEqualizerController::presetIsNotifiedAndSavedOnce() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QSignalSpy changed(&eq, &EqualizerController::changed);
    QSignalSpy bands(&eq, &EqualizerController::bandsChanged);
    QSignalSpy enabled(&eq, &EqualizerController::enabledChanged);
    QSignalSpy current(&eq, &EqualizerController::currentPresetChanged);
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("jazz")));
    QCOMPARE(changed.count(), 1); // one write to the preferences
    QCOMPARE(bands.count(), 1);
    QCOMPARE(enabled.count(), 1);
    QCOMPARE(current.count(), 1);
    // The same again changes nothing (no write).
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("jazz")));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(bands.count(), 1);
    QCOMPARE(current.count(), 1);
}

void TestEqualizerController::currentPresetFollowsTheGains() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    // Flat on start-up: that is the "flat" preset.
    QCOMPARE(eq.currentBuiltInPreset(), QStringLiteral("flat"));
    QVERIFY(eq.currentUserPreset().isEmpty());

    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("rock")));
    QCOMPARE(eq.currentBuiltInPreset(), QStringLiteral("rock"));

    QSignalSpy current(&eq, &EqualizerController::currentPresetChanged);
    eq.setBand(0, eq.bands().at(0) + 0.5);
    QVERIFY(eq.currentBuiltInPreset().isEmpty()); // custom now
    QVERIFY(eq.currentUserPreset().isEmpty());
    QCOMPARE(current.count(), 1);
    eq.setBand(0, eq.bands().at(0) + 0.5);
    QCOMPARE(current.count(), 1); // still custom: no new notification

    eq.setBand(0, eq.bands().at(0) - 1.0);
    QCOMPARE(eq.currentBuiltInPreset(), QStringLiteral("rock")); // back on it

    eq.reset();
    QCOMPARE(eq.currentBuiltInPreset(), QStringLiteral("flat"));

    // The user's preamp is part of the preset; AUTO's computed one is not.
    eq.setAutoPreamp(true);
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("pop")));
    QCOMPARE(eq.currentBuiltInPreset(), QStringLiteral("pop"));
    eq.setAutoPreamp(false);
    eq.setPreamp(-1.0);
    QVERIFY(eq.currentBuiltInPreset().isEmpty());

    // Restoring from the preferences finds the preset too.
    const auto bass = *pulse::settings::builtInEqualizerPreset(QStringLiteral("bass"));
    eq.restore(false, false, 0.0, QList<double>(bass.bandsDb.begin(), bass.bandsDb.end()));
    QCOMPARE(eq.currentBuiltInPreset(), QStringLiteral("bass"));
}

void TestEqualizerController::everyBuiltInPresetFitsAutoAndTheSliders() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    eq.setAutoPreamp(true);
    for (const QString& id : EqualizerController::builtInPresets()) {
        QVERIFY(eq.applyBuiltInPreset(id));
        // Nothing was clamped by the sliders' range: the preset reads back as itself.
        QCOMPARE(eq.currentBuiltInPreset(), id);
        // AUTO has room: the loudest boost is well inside the engine's -20 dB limit, and the
        // result never ends up louder than the input.
        QVERIFY2(eq.effectivePreamp() > -12.0, qPrintable(id));
        QVERIFY2(eq.effectivePreamp() <= 0.0, qPrintable(id));
        QVERIFY2(eq.peakBoostDb() + eq.effectivePreamp() < 0.05, qPrintable(id));
    }
}

void TestEqualizerController::userPresetRoundTrip() {
    auto player = makePlayer();
    UserPresetStore store;
    EqualizerController eq(*player);
    eq.setPresetStore(&store);
    QSignalSpy listChanged(&eq, &EqualizerController::userPresetsChanged);

    eq.setBand(2, 4.5);
    eq.setBand(7, -3.0);
    eq.setPreamp(-1.5);
    eq.setAutoPreamp(true); // not part of a preset
    QCOMPARE(eq.saveUserPreset(QStringLiteral("  My   curve ")),
             EqualizerController::PresetStatus::Added);
    QCOMPARE(listChanged.count(), 1);
    QCOMPARE(eq.userPresets(), QStringList{QStringLiteral("My curve")});
    QCOMPARE(eq.currentUserPreset(), QStringLiteral("My curve"));

    eq.reset();
    eq.setAutoPreamp(false);
    eq.setEnabled(false);
    QVERIFY(eq.currentUserPreset().isEmpty());

    QVERIFY(eq.applyUserPreset(QStringLiteral("my CURVE"))); // any case
    QVERIFY(eq.enabled());
    QCOMPARE(eq.bands().at(2), 4.5);
    QCOMPARE(eq.bands().at(7), -3.0);
    QCOMPARE(eq.preamp(), -1.5);
    QVERIFY(!eq.autoPreamp());
    QCOMPARE(eq.currentUserPreset(), QStringLiteral("My curve"));
}

void TestEqualizerController::savingKeepsTheCurrentPresetSticky() {
    auto player = makePlayer();
    UserPresetStore store;
    EqualizerController eq(*player);
    eq.setPresetStore(&store);
    // A user preset with exactly the curve of a built-in one: right after saving, it is the one
    // shown (not "Rock"), as long as the gains do not move.
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("rock")));
    QCOMPARE(eq.saveUserPreset(QStringLiteral("My rock")),
             EqualizerController::PresetStatus::Added);
    QCOMPARE(eq.currentUserPreset(), QStringLiteral("My rock"));
    QVERIFY(eq.currentBuiltInPreset().isEmpty());
    // Choosing the built-in one switches back.
    eq.reset();
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("rock")));
    QCOMPARE(eq.currentBuiltInPreset(), QStringLiteral("rock"));

    // Saving over an existing name replaces it and reports so.
    eq.setBand(0, 1.0);
    QCOMPARE(eq.saveUserPreset(QStringLiteral("my ROCK")),
             EqualizerController::PresetStatus::Replaced);
    QCOMPARE(eq.userPresets(), QStringList{QStringLiteral("my ROCK")});
    QCOMPARE(eq.currentUserPreset(), QStringLiteral("my ROCK"));
}

void TestEqualizerController::deletingAUserPreset() {
    auto player = makePlayer();
    UserPresetStore store;
    EqualizerController eq(*player);
    eq.setPresetStore(&store);
    eq.setBand(1, 5.0);
    QCOMPARE(eq.saveUserPreset(QStringLiteral("mine")), EqualizerController::PresetStatus::Added);
    QSignalSpy listChanged(&eq, &EqualizerController::userPresetsChanged);
    QSignalSpy current(&eq, &EqualizerController::currentPresetChanged);
    QVERIFY(eq.deleteUserPreset(QStringLiteral("MINE")));
    QCOMPARE(listChanged.count(), 1);
    QCOMPARE(current.count(), 1); // its name is no longer shown
    QVERIFY(eq.userPresets().isEmpty());
    QVERIFY(eq.currentUserPreset().isEmpty());
    // The gains stay as they were.
    QCOMPARE(eq.bands().at(1), 5.0);
    QVERIFY(!eq.deleteUserPreset(QStringLiteral("mine")));
    QCOMPARE(listChanged.count(), 1);
    QVERIFY(!eq.applyUserPreset(QStringLiteral("mine")));
}

void TestEqualizerController::presetNameChecks() {
    auto player = makePlayer();
    UserPresetStore store;
    EqualizerController eq(*player);
    eq.setPresetStore(&store);
    using Status = EqualizerController::PresetStatus;
    QCOMPARE(eq.checkPresetName(QString()), Status::InvalidName);
    QCOMPARE(eq.checkPresetName(QStringLiteral("  ")), Status::InvalidName);
    QCOMPARE(eq.checkPresetName(QStringLiteral("new")), Status::Added);
    QCOMPARE(eq.saveUserPreset(QString()), Status::InvalidName);
    QVERIFY(eq.userPresets().isEmpty());
    QCOMPARE(eq.saveUserPreset(QStringLiteral("new")), Status::Added);
    QCOMPARE(eq.checkPresetName(QStringLiteral(" NEW ")), Status::Replaced);
    // A user preset may have the display name of a built-in one: they are different lists.
    QCOMPARE(eq.checkPresetName(QStringLiteral("Rock")), Status::Added);
    QCOMPARE(EqualizerController::maxPresetNameLength(), UserPresetStore::kMaxNameLength);
}

void TestEqualizerController::withoutAStoreUserPresetsFail() {
    auto player = makePlayer();
    EqualizerController eq(*player);
    QVERIFY(eq.userPresets().isEmpty());
    QCOMPARE(eq.saveUserPreset(QStringLiteral("x")),
             EqualizerController::PresetStatus::WriteFailed);
    QCOMPARE(eq.checkPresetName(QStringLiteral("x")),
             EqualizerController::PresetStatus::WriteFailed);
    QVERIFY(!eq.applyUserPreset(QStringLiteral("x")));
    QVERIFY(!eq.deleteUserPreset(QStringLiteral("x")));
    // The built-in ones need nothing.
    QVERIFY(eq.applyBuiltInPreset(QStringLiteral("flat")));
}

QTEST_MAIN(TestEqualizerController)
#include "test_equalizercontroller.moc"
