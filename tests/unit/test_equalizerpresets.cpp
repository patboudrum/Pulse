#include "settings/EqualizerPresets.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <set>

using pulse::settings::EqualizerPreset;
using pulse::settings::UserPresetStore;

namespace {

QString pathIn(const QTemporaryDir& dir) {
    return dir.filePath(QStringLiteral("eq-presets.json"));
}

EqualizerPreset sample(double seed = 1.0) {
    EqualizerPreset preset;
    preset.preampDb = -2.5;
    for (std::size_t i = 0; i < preset.bandsDb.size(); ++i) {
        preset.bandsDb[i] = seed * (static_cast<double>(i) - 4.0) / 2.0;
    }
    return preset;
}

void writeText(const QString& path, const QByteArray& text) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

} // namespace

class TestEqualizerPresets : public QObject {
    Q_OBJECT

private slots:
    void builtInsAreWellFormed();
    void builtInsStartWithFlat();
    void builtInLookup();
    void namesAreCleanedUp_data();
    void namesAreCleanedUp();
    void longNamesAreCutWithoutBreakingACharacter();
    void saveAndReload();
    void sameNameInOtherLettersReplaces();
    void invalidNameIsRefused();
    void namesAreSorted();
    void removeDeletes();
    void gainsAreClampedOnSave();
    void memoryOnlyStoreWorks();
    void badEntriesAreDroppedGoodOnesKept();
    void corruptFileIsKeptAsBadAndReplaced();
    void tooManyPresetsAreRefused();
    void failedWriteChangesNothing();
};

void TestEqualizerPresets::builtInsAreWellFormed() {
    const auto presets = pulse::settings::builtInEqualizerPresets();
    QVERIFY(presets.size() >= 10);
    std::set<QString> ids;
    for (const auto& entry : presets) {
        const QString id = QString::fromLatin1(entry.id);
        QVERIFY2(!id.isEmpty() && id == id.toLower() && !id.contains(QLatin1Char(' ')),
                 qPrintable(id));
        QVERIFY2(ids.insert(id).second, "duplicate id");
        // Within what the interface can show.
        QVERIFY(std::abs(entry.preset.preampDb) <= 12.0);
        for (const double gain : entry.preset.bandsDb) {
            QVERIFY2(std::abs(gain) <= 12.0, qPrintable(id));
        }
    }
}

void TestEqualizerPresets::builtInsStartWithFlat() {
    const auto presets = pulse::settings::builtInEqualizerPresets();
    QCOMPARE(QString::fromLatin1(presets.front().id), QStringLiteral("flat"));
    QCOMPARE(presets.front().preset, EqualizerPreset{});
    // Every other preset actually changes the sound.
    for (std::size_t i = 1; i < presets.size(); ++i) {
        QVERIFY2(!(presets[i].preset == EqualizerPreset{}), presets[i].id);
    }
}

void TestEqualizerPresets::builtInLookup() {
    QVERIFY(pulse::settings::builtInEqualizerPreset(QStringLiteral("rock")).has_value());
    QVERIFY(!pulse::settings::builtInEqualizerPreset(QStringLiteral("nope")).has_value());
    QVERIFY(!pulse::settings::builtInEqualizerPreset(QStringLiteral("Rock")).has_value());
    QVERIFY(!pulse::settings::builtInEqualizerPreset(QString()).has_value());
}

void TestEqualizerPresets::namesAreCleanedUp_data() {
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("expected");
    QTest::newRow("plain") << "Rock" << "Rock";
    QTest::newRow("trimmed") << "  Rock  " << "Rock";
    QTest::newRow("inner spaces") << "My   rock" << "My rock";
    QTest::newRow("tab and newline") << "My\trock\n2" << "My rock 2";
    QTest::newRow("control chars")
        << QString(QStringLiteral("a") + QChar(0x01) + QStringLiteral("b")) << "ab";
    QTest::newRow("empty") << "" << "";
    QTest::newRow("blank") << " \t " << "";
    QTest::newRow("accents") << "  Café  Crème " << "Café Crème";
}

void TestEqualizerPresets::namesAreCleanedUp() {
    QFETCH(QString, input);
    QFETCH(QString, expected);
    QCOMPARE(UserPresetStore::cleanName(input), expected);
}

void TestEqualizerPresets::longNamesAreCutWithoutBreakingACharacter() {
    const QString plain = QString(100, QLatin1Char('x'));
    QCOMPARE(UserPresetStore::cleanName(plain).size(), UserPresetStore::kMaxNameLength);
    // 39 letters then an emoji (a surrogate pair): the cut would fall inside the pair.
    const QString emoji = QString(UserPresetStore::kMaxNameLength - 1, QLatin1Char('x')) +
                          QString::fromUtf8("\xF0\x9F\x8E\xB8");
    const QString cut = UserPresetStore::cleanName(emoji);
    QCOMPARE(cut, QString(UserPresetStore::kMaxNameLength - 1, QLatin1Char('x')));
    QVERIFY(!cut.back().isHighSurrogate());
}

void TestEqualizerPresets::saveAndReload() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    {
        UserPresetStore store(pathIn(dir));
        QVERIFY(store.names().isEmpty());
        QCOMPARE(store.save(QStringLiteral("My rock"), sample(1.0)),
                 UserPresetStore::SaveResult::Added);
        QCOMPARE(store.save(QStringLiteral("Café"), sample(-1.0)),
                 UserPresetStore::SaveResult::Added);
    }
    UserPresetStore reloaded(pathIn(dir));
    QCOMPARE(reloaded.names(), (QStringList{QStringLiteral("Café"), QStringLiteral("My rock")}));
    QCOMPARE(*reloaded.preset(QStringLiteral("My rock")), sample(1.0));
    QCOMPARE(*reloaded.preset(QStringLiteral("Café")), sample(-1.0));
    QVERIFY(!reloaded.preset(QStringLiteral("absent")).has_value());
}

void TestEqualizerPresets::sameNameInOtherLettersReplaces() {
    UserPresetStore store;
    QCOMPARE(store.save(QStringLiteral("My Rock"), sample(1.0)),
             UserPresetStore::SaveResult::Added);
    QCOMPARE(store.save(QStringLiteral("  my  ROCK "), sample(2.0)),
             UserPresetStore::SaveResult::Replaced);
    QCOMPARE(store.names(), QStringList{QStringLiteral("my ROCK")}); // the new spelling
    QCOMPARE(*store.preset(QStringLiteral("MY rock")), sample(2.0));
    QCOMPARE(store.findName(QStringLiteral("my rock")), QStringLiteral("my ROCK"));
    QVERIFY(store.findName(QStringLiteral("other")).isEmpty());
}

void TestEqualizerPresets::invalidNameIsRefused() {
    UserPresetStore store;
    QCOMPARE(store.save(QString(), sample()), UserPresetStore::SaveResult::InvalidName);
    QCOMPARE(store.save(QStringLiteral("  \t "), sample()),
             UserPresetStore::SaveResult::InvalidName);
    QVERIFY(store.names().isEmpty());
    QVERIFY(store.findName(QString()).isEmpty());
}

void TestEqualizerPresets::namesAreSorted() {
    UserPresetStore store;
    for (const char* name : {"zebra", "Apple", "banana", "Cherry"}) {
        store.save(QString::fromLatin1(name), sample());
    }
    QCOMPARE(store.names(), (QStringList{QStringLiteral("Apple"), QStringLiteral("banana"),
                                         QStringLiteral("Cherry"), QStringLiteral("zebra")}));
}

void TestEqualizerPresets::removeDeletes() {
    QTemporaryDir dir;
    UserPresetStore store(pathIn(dir));
    store.save(QStringLiteral("a"), sample());
    store.save(QStringLiteral("b"), sample());
    QVERIFY(store.remove(QStringLiteral("A")));
    QVERIFY(!store.remove(QStringLiteral("A")));
    QVERIFY(!store.remove(QString()));
    QCOMPARE(store.names(), QStringList{QStringLiteral("b")});
    UserPresetStore reloaded(pathIn(dir));
    QCOMPARE(reloaded.names(), QStringList{QStringLiteral("b")});
}

void TestEqualizerPresets::gainsAreClampedOnSave() {
    UserPresetStore store;
    EqualizerPreset wild;
    wild.preampDb = 99.0;
    wild.bandsDb[0] = -99.0;
    wild.bandsDb[1] = std::nan("");
    wild.bandsDb[2] = 5.0;
    store.save(QStringLiteral("wild"), wild);
    const auto saved = store.preset(QStringLiteral("wild"));
    QVERIFY(saved);
    QCOMPARE(saved->preampDb, pulse::settings::kEqualizerMaxDb);
    QCOMPARE(saved->bandsDb[0], -pulse::settings::kEqualizerMaxDb);
    QCOMPARE(saved->bandsDb[1], 0.0);
    QCOMPARE(saved->bandsDb[2], 5.0);
}

void TestEqualizerPresets::memoryOnlyStoreWorks() {
    UserPresetStore store;
    QCOMPARE(store.save(QStringLiteral("x"), sample()), UserPresetStore::SaveResult::Added);
    QVERIFY(store.remove(QStringLiteral("x")));
}

void TestEqualizerPresets::badEntriesAreDroppedGoodOnesKept() {
    QTemporaryDir dir;
    const QString path = pathIn(dir);
    const QJsonArray ten{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    const QJsonArray nine{1, 2, 3, 4, 5, 6, 7, 8, 9};
    const QJsonArray presets{
        QJsonObject{{"name", "good"}, {"preamp", -1.5}, {"bands", ten}},
        QJsonObject{{"name", ""}, {"preamp", 0}, {"bands", ten}},       // no name
        QJsonObject{{"name", "short"}, {"preamp", 0}, {"bands", nine}}, // nine bands
        QJsonObject{{"name", "nobands"}, {"preamp", 0}},                // no bands
        QJsonObject{{"name", "loud"}, {"preamp", 500}, {"bands", ten}}, // clamped, kept
        QJsonObject{{"name", "GOOD"}, {"preamp", 3.0}, {"bands", ten}}, // same name: later wins
        QJsonValue(7),                                                  // not an object
        QJsonObject{{"name", "words"},
                    {"preamp", "x"},
                    {"bands", QJsonArray{"a", 1, 2, 3, 4, 5, 6, 7, 8, 9}}},
    };
    writeText(path, QJsonDocument(QJsonObject{{"version", 1}, {"presets", presets}}).toJson());

    UserPresetStore store(path);
    QCOMPARE(store.names(), (QStringList{QStringLiteral("GOOD"), QStringLiteral("loud"),
                                         QStringLiteral("words")}));
    QCOMPARE(store.preset(QStringLiteral("good"))->preampDb, 3.0);
    QCOMPARE(store.preset(QStringLiteral("loud"))->preampDb, pulse::settings::kEqualizerMaxDb);
    // Non-numbers become 0 rather than losing the preset.
    QCOMPARE(store.preset(QStringLiteral("words"))->preampDb, 0.0);
    QCOMPARE(store.preset(QStringLiteral("words"))->bandsDb[0], 0.0);
    QCOMPARE(store.preset(QStringLiteral("words"))->bandsDb[1], 1.0);
}

void TestEqualizerPresets::corruptFileIsKeptAsBadAndReplaced() {
    QTemporaryDir dir;
    const QString path = pathIn(dir);
    writeText(path, "{ this is not json");
    {
        UserPresetStore store(path);
        QVERIFY(store.names().isEmpty());
        QVERIFY(QFile::exists(path + QStringLiteral(".bad")));
        QVERIFY(!QFile::exists(path));
        // It works again.
        QCOMPARE(store.save(QStringLiteral("fresh"), sample()), UserPresetStore::SaveResult::Added);
    }
    QCOMPARE(UserPresetStore(path).names(), QStringList{QStringLiteral("fresh")});

    // A valid JSON of the wrong shape counts as corrupt too.
    writeText(path, "[1, 2, 3]");
    QVERIFY(UserPresetStore(path).names().isEmpty());
}

void TestEqualizerPresets::tooManyPresetsAreRefused() {
    UserPresetStore store;
    for (int i = 0; i < UserPresetStore::kMaxPresets; ++i) {
        QCOMPARE(store.save(QStringLiteral("p%1").arg(i), sample()),
                 UserPresetStore::SaveResult::Added);
    }
    QCOMPARE(store.save(QStringLiteral("one more"), sample()),
             UserPresetStore::SaveResult::TooMany);
    // Replacing an existing one is still allowed.
    QCOMPARE(store.save(QStringLiteral("P3"), sample(2.0)), UserPresetStore::SaveResult::Replaced);
    QCOMPARE(store.names().size(), UserPresetStore::kMaxPresets);
}

void TestEqualizerPresets::failedWriteChangesNothing() {
    QTemporaryDir dir;
    // A file where the folder should be: the folder cannot be created.
    const QString blocker = dir.filePath(QStringLiteral("blocker"));
    writeText(blocker, "x");
    UserPresetStore store(blocker + QStringLiteral("/eq-presets.json"));
    QCOMPARE(store.save(QStringLiteral("a"), sample()), UserPresetStore::SaveResult::WriteFailed);
    QVERIFY(store.names().isEmpty());
}

QTEST_MAIN(TestEqualizerPresets)
#include "test_equalizerpresets.moc"
