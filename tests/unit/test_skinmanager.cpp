#include "skins/SkinLoader.h"
#include "ui/IconProvider.h"
#include "ui/SkinManager.h"
#include "ui/Theme.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using pulse::skins::SkinCatalog;
using pulse::ui::SkinManager;
using pulse::ui::Theme;

using namespace Qt::StringLiterals;

class TestSkinManager : public QObject {
    Q_OBJECT

private slots:
    void cleanup();

    void startsOnTheBuiltinSkin();
    void startAppliesTheRequestedSkin();
    void startFallsBackWithoutForgettingThePreference();
    void applyChangesTheThemeAtOnce();
    void applyChangesThePlayerLayoutWithTheSkin();
    void applyOfAnUnusableSkinChangesNothing();
    void applyOfTheSkinInUseDoesNothing();
    void chosenSkinIsAnnouncedButNotAFallback();
    void listDescribesEverySkin();
    void rescanFindsASkinDroppedIn();
    void skinFontsAreRegisteredThenReleased();
    void aRefusedFontLeavesTheCurrentSkinInPlace();
    void skinIconsReplaceTheBuiltInOnes();
    void previewProviderServesThePreviewOnly();
    void themeRevisionGrowsOnEverySwap();
};

namespace {

const QString kBuiltinDir = QStringLiteral(PULSE_SOURCE_DIR "/skins");
/// How many skins ship in `/skins` (Glass Dark, Neon, Light, Retro).
constexpr int kBuiltinCount = 4;

QByteArray png(const QColor& color) {
    QImage image(16, 10, QImage::Format_ARGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QByteArray manifest(const QString& name, const QString& tokens, const QString& assets = {}) {
    return QStringLiteral(R"({"schemaVersion": 1, "name": "%1", "author": "Me", "version": "1.2"%2,
                             "tokens": %3})")
        .arg(name, assets.isEmpty() ? QString() : u", "_s + assets, tokens)
        .toUtf8();
}

const QString kRedTokens = QStringLiteral(
    R"({"colors": {"accent": "#ff0000", "text": "#010203"}, "metrics": {"cornerRadius": 3}})");

const QByteArray kPlainSvg =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><rect width="24" height="24" fill="currentColor"/></svg>)";

/// Fixture: a throw-away user skins folder, a catalog over it and the built-in skins, a theme.
struct Setup {
    QTemporaryDir user;
    Theme theme{nullptr};
    std::unique_ptr<SkinManager> manager;

    Setup() {
        manager = std::make_unique<SkinManager>(SkinCatalog(kBuiltinDir, user.path()), theme);
    }
    QString path(const QString& relative) const { return user.filePath(relative); }
};

} // namespace

void TestSkinManager::cleanup() {
    pulse::ui::setSkinIcons({}); // global state: never leak a skin's icons into the next test
}

void TestSkinManager::startsOnTheBuiltinSkin() {
    Setup s;
    s.manager->start(u"pulse-glass-dark"_s);
    QCOMPARE(s.manager->activeSkin(), u"pulse-glass-dark"_s);
    QCOMPARE(s.theme.skinName(), u"Pulse Glass Dark"_s);
    QVERIFY(s.manager->failedSkin().isEmpty());
    QVERIFY(s.manager->failedReason().isEmpty());
}

void TestSkinManager::startAppliesTheRequestedSkin() {
    Setup s;
    writeFile(s.path(u"red/skin.json"_s), manifest(u"Red"_s, kRedTokens));
    s.manager->start(u"red"_s);
    QCOMPARE(s.manager->activeSkin(), u"red"_s);
    QCOMPARE(s.theme.skinName(), u"Red"_s);
    QCOMPARE(s.theme.accent(), QColor(255, 0, 0));
    QCOMPARE(s.theme.cornerRadius(), 3);
}

void TestSkinManager::startFallsBackWithoutForgettingThePreference() {
    Setup s;
    QSignalSpy chosen(s.manager.get(), &SkinManager::skinChosen);
    writeFile(s.path(u"broken/skin.json"_s), "{ not json");

    s.manager->start(u"broken"_s);
    QCOMPARE(s.manager->activeSkin(), u"pulse-glass-dark"_s);
    QCOMPARE(s.theme.skinName(), u"Pulse Glass Dark"_s);
    QCOMPARE(s.manager->failedSkin(), u"broken"_s);
    QVERIFY(!s.manager->failedReason().isEmpty());
    // Not a user choice: the preference (the application stores what `skinChosen` says) stays.
    QCOMPARE(chosen.count(), 0);

    s.manager->start(u"gone"_s); // a skin that does not exist at all
    QCOMPARE(s.manager->activeSkin(), u"pulse-glass-dark"_s);
    QCOMPARE(s.manager->failedSkin(), u"gone"_s);
}

void TestSkinManager::applyChangesTheThemeAtOnce() {
    Setup s;
    writeFile(s.path(u"red/skin.json"_s), manifest(u"Red"_s, kRedTokens));
    s.manager->start(u"pulse-glass-dark"_s);
    s.manager->rescan();

    QSignalSpy themeChanged(&s.theme, &Theme::tokensChanged);
    QSignalSpy activeChanged(s.manager.get(), &SkinManager::activeSkinChanged);
    QVERIFY(s.manager->apply(u"red"_s));
    QCOMPARE(themeChanged.count(), 1);
    QCOMPARE(activeChanged.count(), 1);
    QCOMPARE(s.manager->activeSkin(), u"red"_s);
    QCOMPARE(s.theme.text(), QColor(1, 2, 3));

    // And back: the built-in skin restores every token (nothing of "red" is left behind).
    QVERIFY(s.manager->apply(u"pulse-glass-dark"_s));
    QVERIFY(s.theme.tokens() == pulse::skins::ThemeTokens{});
}

void TestSkinManager::applyChangesThePlayerLayoutWithTheSkin() {
    Setup s;
    s.manager->start(u"pulse-glass-dark"_s);
    QVERIFY(s.theme.playerLayout() == pulse::skins::PlayerLayout{});

    // Retro arranges the player differently, in the same swap as its colours...
    QSignalSpy themeChanged(&s.theme, &Theme::tokensChanged);
    QVERIFY(s.manager->apply(u"pulse-retro"_s));
    QCOMPARE(themeChanged.count(), 1);
    QCOMPARE(s.theme.playerZones(),
             (QStringList{u"display"_s, u"levels"_s, u"seek"_s, u"controls"_s}));
    QCOMPARE(s.theme.playerMargin(), 8);
    QCOMPARE(s.theme.playerDisplayHeight(), 92);

    // ...and going back leaves nothing of it.
    QVERIFY(s.manager->apply(u"pulse-glass-dark"_s));
    QVERIFY(s.theme.playerLayout() == pulse::skins::PlayerLayout{});

    // A skin whose layout is wrong is refused as a whole and the look in use stays.
    writeFile(s.path(u"badlayout/skin.json"_s),
              QByteArray(R"({"schemaVersion": 1, "name": "Bad", "tokens": {},
                             "layout": {"player": {"clock": "middle"}}})"));
    s.manager->rescan();
    QVERIFY(s.manager->apply(u"pulse-retro"_s));
    QVERIFY(!s.manager->apply(u"badlayout"_s));
    QVERIFY(s.manager->failedReason().contains(u"layout.player.clock"_s));
    QCOMPARE(s.manager->activeSkin(), u"pulse-retro"_s);
    QCOMPARE(s.theme.playerMargin(), 8);
}

void TestSkinManager::applyOfAnUnusableSkinChangesNothing() {
    Setup s;
    writeFile(s.path(u"red/skin.json"_s), manifest(u"Red"_s, kRedTokens));
    writeFile(s.path(u"bad/skin.json"_s), manifest(u"Bad"_s, R"({"colors": {"text": "nope"}})"));
    writeFile(s.path(u"nofont/skin.json"_s),
              manifest(u"No font"_s, u"{}"_s, uR"("assets": {"fonts": ["missing.ttf"]})"_s));
    s.manager->start(u"red"_s);
    s.manager->rescan();

    QSignalSpy themeChanged(&s.theme, &Theme::tokensChanged);
    QSignalSpy chosen(s.manager.get(), &SkinManager::skinChosen);
    for (const QString& id : {u"bad"_s, u"nofont"_s, u"missing"_s, u"../etc"_s}) {
        QVERIFY2(!s.manager->apply(id), qPrintable(id));
        QCOMPARE(s.manager->failedSkin(), id);
        QVERIFY(!s.manager->failedReason().isEmpty());
        QCOMPARE(s.manager->activeSkin(), u"red"_s);
        QCOMPARE(s.theme.accent(), QColor(255, 0, 0));
    }
    QCOMPARE(themeChanged.count(), 0);
    QCOMPARE(chosen.count(), 0);

    // A good switch clears the complaint.
    QVERIFY(s.manager->apply(u"pulse-glass-dark"_s));
    QVERIFY(s.manager->failedSkin().isEmpty());
}

void TestSkinManager::applyOfTheSkinInUseDoesNothing() {
    Setup s;
    s.manager->start(u"pulse-glass-dark"_s);
    QSignalSpy themeChanged(&s.theme, &Theme::tokensChanged);
    QSignalSpy chosen(s.manager.get(), &SkinManager::skinChosen);
    QVERIFY(s.manager->apply(u"pulse-glass-dark"_s));
    QCOMPARE(themeChanged.count(), 0);
    QCOMPARE(chosen.count(), 0);
}

void TestSkinManager::chosenSkinIsAnnouncedButNotAFallback() {
    Setup s;
    writeFile(s.path(u"red/skin.json"_s), manifest(u"Red"_s, kRedTokens));
    s.manager->start(u"pulse-glass-dark"_s);
    s.manager->rescan();
    QSignalSpy chosen(s.manager.get(), &SkinManager::skinChosen);
    QVERIFY(s.manager->apply(u"red"_s));
    QCOMPARE(chosen.count(), 1);
    QCOMPARE(chosen.first().first().toString(), u"red"_s);
}

void TestSkinManager::listDescribesEverySkin() {
    Setup s;
    writeFile(s.path(u"red/skin.json"_s),
              manifest(u"Red"_s, kRedTokens, uR"("preview": "p.png")"_s));
    writeFile(s.path(u"red/p.png"_s), png(Qt::red));
    writeFile(s.path(u"bad/skin.json"_s), "{}");
    s.manager->start(u"red"_s);

    QCOMPARE(s.manager->skins().size(), kBuiltinCount + 2);
    QVariantMap builtin;
    QVariantMap red;
    QVariantMap bad;
    for (const QVariant& entry : s.manager->skins()) {
        const QVariantMap row = entry.toMap();
        if (row[u"id"_s] == u"red"_s) {
            red = row;
        } else if (row[u"id"_s] == u"bad"_s) {
            bad = row;
        } else if (row[u"id"_s] == u"pulse-glass-dark"_s) {
            builtin = row;
        }
    }
    QCOMPARE(builtin[u"id"_s].toString(), u"pulse-glass-dark"_s);
    QCOMPARE(builtin[u"name"_s].toString(), u"Pulse Glass Dark"_s);
    QVERIFY(builtin[u"builtin"_s].toBool());
    QVERIFY(builtin[u"valid"_s].toBool());
    QVERIFY(!builtin[u"active"_s].toBool());
    QVERIFY(builtin[u"hasPreview"_s].toBool()); // every shipped skin has its preview

    QCOMPARE(red[u"name"_s].toString(), u"Red"_s);
    QCOMPARE(red[u"author"_s].toString(), u"Me"_s);
    QCOMPARE(red[u"version"_s].toString(), u"1.2"_s);
    QVERIFY(red[u"active"_s].toBool());
    QVERIFY(!red[u"builtin"_s].toBool());
    QVERIFY(red[u"hasPreview"_s].toBool());
    QCOMPARE(red[u"colors"_s].toMap()[u"accent"_s].value<QColor>(), QColor(255, 0, 0));
    QCOMPARE(red[u"cornerRadius"_s].toInt(), 3);

    // An unusable skin is listed, under its id, with the reason.
    QVERIFY(!bad[u"valid"_s].toBool());
    QCOMPARE(bad[u"name"_s].toString(), u"bad"_s);
    QVERIFY(!bad[u"error"_s].toString().isEmpty());
    QVERIFY(!bad[u"hasPreview"_s].toBool());
}

void TestSkinManager::rescanFindsASkinDroppedIn() {
    Setup s;
    s.manager->start(u"pulse-glass-dark"_s);
    QCOMPARE(s.manager->skins().size(), kBuiltinCount);
    const int revision = s.manager->revision();

    QSignalSpy listChanged(s.manager.get(), &SkinManager::skinsChanged);
    writeFile(s.path(u"later/skin.json"_s), manifest(u"Later"_s, u"{}"_s));
    s.manager->rescan();
    QCOMPARE(s.manager->skins().size(), kBuiltinCount + 1);
    QVERIFY(s.manager->revision() > revision);
    QVERIFY(listChanged.count() >= 1);
    QVERIFY(s.manager->apply(u"later"_s));
}

void TestSkinManager::skinFontsAreRegisteredThenReleased() {
    if (QFontDatabase::families().contains(u"JetBrains Mono"_s)) {
        QSKIP("JetBrains Mono is installed on this system: cannot tell the skin's copy apart");
    }
    Setup s;
    // A real font file, shipped by the skin under another file name.
    const QByteArray font = readFile(
        QStringLiteral(PULSE_SOURCE_DIR "/resources/fonts/jetbrains-mono/JetBrainsMono-Bold.ttf"));
    QVERIFY(!font.isEmpty());
    writeFile(s.path(u"typo/skin.json"_s),
              manifest(u"Typo"_s, u"{}"_s, uR"("assets": {"fonts": ["f.ttf"]})"_s));
    writeFile(s.path(u"typo/f.ttf"_s), font);
    s.manager->start(u"pulse-glass-dark"_s);
    s.manager->rescan();

    QVERIFY(s.manager->apply(u"typo"_s));
    QVERIFY(QFontDatabase::families().contains(u"JetBrains Mono"_s));
    // Leaving the skin releases its fonts.
    QVERIFY(s.manager->apply(u"pulse-glass-dark"_s));
    QVERIFY(!QFontDatabase::families().contains(u"JetBrains Mono"_s));
    // And they come back with the skin; the manager's destructor releases them for good.
    QVERIFY(s.manager->apply(u"typo"_s));
    QVERIFY(QFontDatabase::families().contains(u"JetBrains Mono"_s));
    s.manager.reset();
    QVERIFY(!QFontDatabase::families().contains(u"JetBrains Mono"_s));
}

void TestSkinManager::aRefusedFontLeavesTheCurrentSkinInPlace() {
    Setup s;
    // Passes the loader's signature check (it starts like a TrueType file) but is not a font.
    const QByteArray notAFont = QByteArray("\x00\x01\x00\x00", 4) + QByteArray(200, 'x');
    writeFile(s.path(u"junk/skin.json"_s),
              manifest(u"Junk"_s, kRedTokens, uR"("assets": {"fonts": ["f.ttf"]})"_s));
    writeFile(s.path(u"junk/f.ttf"_s), notAFont);
    writeFile(s.path(u"red/skin.json"_s), manifest(u"Red"_s, kRedTokens));
    s.manager->start(u"red"_s);
    s.manager->rescan();

    QSignalSpy themeChanged(&s.theme, &Theme::tokensChanged);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u".*"_s));
    QVERIFY(!s.manager->apply(u"junk"_s));
    QCOMPARE(s.manager->activeSkin(), u"red"_s);
    QCOMPARE(themeChanged.count(), 0);
    QVERIFY(s.manager->failedReason().contains(u"f.ttf"_s));
}

void TestSkinManager::skinIconsReplaceTheBuiltInOnes() {
    Setup s;
    writeFile(s.path(u"icons/skin.json"_s),
              manifest(u"Icons"_s, u"{}"_s, uR"("assets": {"icons": {"play": "play.svg"}})"_s));
    writeFile(s.path(u"icons/play.svg"_s), kPlainSvg);
    s.manager->start(u"pulse-glass-dark"_s);
    s.manager->rescan();

    const QSize size(24, 24);
    const QImage before = pulse::ui::renderIcon(u"play"_s, Qt::white, size);
    QVERIFY(s.manager->apply(u"icons"_s));
    const QImage skinned = pulse::ui::renderIcon(u"play"_s, QColor(0, 255, 0), size);
    // The skin's icon is a full square in the requested colour; the built-in one is an outline.
    QCOMPARE(skinned.convertToFormat(QImage::Format_ARGB32).pixelColor(12, 12), QColor(0, 255, 0));
    QCOMPARE(skinned.convertToFormat(QImage::Format_ARGB32).pixelColor(1, 1), QColor(0, 255, 0));
    // Icons the skin does not name stay the built-in ones.
    QVERIFY(!pulse::ui::renderIcon(u"pause"_s, Qt::white, size).isNull());

    QVERIFY(s.manager->apply(u"pulse-glass-dark"_s));
    QCOMPARE(pulse::ui::renderIcon(u"play"_s, Qt::white, size), before);
}

void TestSkinManager::previewProviderServesThePreviewOnly() {
    Setup s;
    writeFile(s.path(u"pic/skin.json"_s), manifest(u"Pic"_s, u"{}"_s, uR"("preview": "p.png")"_s));
    writeFile(s.path(u"pic/p.png"_s), png(QColor(0, 0, 255)));
    writeFile(s.path(u"plain/skin.json"_s), manifest(u"Plain"_s, u"{}"_s));
    s.manager->start(u"pulse-glass-dark"_s);

    std::unique_ptr<QQuickImageProvider> provider(s.manager->createPreviewProvider());
    QSize size;
    const QImage image = provider->requestImage(u"pic?v=3"_s, &size, QSize());
    QCOMPARE(size, QSize(16, 10));
    QCOMPARE(image.convertToFormat(QImage::Format_ARGB32).pixelColor(3, 3), QColor(0, 0, 255));

    QVERIFY(provider->requestImage(u"plain"_s, &size, QSize()).isNull());
    QCOMPARE(size, QSize(0, 0));
    QVERIFY(provider->requestImage(u"unknown"_s, &size, QSize()).isNull());
    // Nothing that could leave the skins folders.
    QVERIFY(provider->requestImage(u"../pic"_s, &size, QSize()).isNull());
    QVERIFY(provider->requestImage(u"/etc/passwd"_s, &size, QSize()).isNull());

    // A skin dropped in later is served after a rescan (the provider shares the catalog).
    writeFile(s.path(u"late/skin.json"_s),
              manifest(u"Late"_s, u"{}"_s, uR"("preview": "p.png")"_s));
    writeFile(s.path(u"late/p.png"_s), png(Qt::green));
    QVERIFY(provider->requestImage(u"late"_s, &size, QSize()).isNull());
    s.manager->rescan();
    QVERIFY(!provider->requestImage(u"late"_s, &size, QSize()).isNull());
}

void TestSkinManager::themeRevisionGrowsOnEverySwap() {
    Setup s;
    writeFile(s.path(u"a/skin.json"_s), manifest(u"A"_s, u"{}"_s));
    s.manager->start(u"pulse-glass-dark"_s);
    s.manager->rescan();
    const int start = s.theme.skinRevision();
    // "a" has the same tokens as the default, only its name differs: still a swap (its icons may
    // differ), so the revision grows and QML bindings (icons) are evaluated again.
    QVERIFY(s.manager->apply(u"a"_s));
    QVERIFY(s.theme.skinRevision() > start);
}

QTEST_MAIN(TestSkinManager)
#include "test_skinmanager.moc"
