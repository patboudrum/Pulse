#include "ZipBuilder.h"
#include "skins/SkinLoader.h"
#include "skins/SkinPackage.h"

#include <QBuffer>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cmath>

using pulse::skins::Skin;
using pulse::skins::SkinCatalog;
using pulse::skins::SkinInfo;
using pulse::skins::ThemeTokens;

using namespace Qt::StringLiterals;

class TestSkinLoader : public QObject {
    Q_OBJECT

private slots:
    void builtinSkinLoads();
    void shippedSkinsAreValidAndDistinct();
    void shippedSkinsAreReadable();
    void skinTemplateIsValid();
    void folderSkinLoadsWithItsAssets();
    void archiveSkinLoadsWithItsAssets();
    void archiveWithOneTopLevelFolderLoads();
    void archiveLayoutProblems();
    void scanListsUserSkins();
    void previewIsReadWithoutTheOtherAssets();
    void builtinIdWinsOverUserSkin();
    void unusableEntriesAreIgnoredOrReported();
    void resolveFallsBackToTheDefault();
    void resolveSurvivesAMissingBuiltinSkin();
    void badAssetsAreRejected_data();
    void badAssetsAreRejected();
    void symlinkLeavingTheSkinIsRefused();
    void hostileArchiveIsRefused();
    void defaultUserDirIsUnderTheDataFolder();
};

namespace {

const QString kBuiltinDir = QStringLiteral(PULSE_SOURCE_DIR "/skins");
/// How many skins ship in `/skins` (Glass Dark, Neon, Light, Retro).
constexpr int kBuiltinCount = 4;

QByteArray png(int side = 8) {
    QImage image(side, side, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

const QByteArray kFont = QByteArray("\x00\x01\x00\x00", 4) + QByteArray(64, 'f');
const QByteArray kSvg =
    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><defs><path id="p" d="M0 0h24"/></defs><use href="#p"/></svg>)";

/// A valid manifest with the given extra members (`"tokens": {}` unless @p extra has its own).
QByteArray manifest(const QByteArray& extra = {}) {
    const QByteArray tokens = extra.contains("\"tokens\"") ? "" : R"(, "tokens": {})";
    return R"({"schemaVersion": 1, "name": "Mine", "author": "Me", "version": "1.0.0",
               "license": "MIT")" +
           tokens + (extra.isEmpty() ? QByteArray() : "," + extra) + "}";
}

const QByteArray kFullManifest = manifest(R"(
    "preview": "preview.png",
    "assets": {"fonts": ["fonts/F.ttf"], "icons": {"play": "icons/play.svg"}},
    "tokens": {"colors": {"accent": "#ff0000"}})");

void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

/// A skin folder `<root>/<id>` with the given files.
void writeFolderSkin(const QString& root, const QString& id,
                     const QList<std::pair<QString, QByteArray>>& files) {
    for (const auto& [path, data] : files) {
        writeFile(root + u'/' + id + u'/' + path, data);
    }
}

QList<std::pair<QString, QByteArray>> fullFiles() {
    return {{u"skin.json"_s, kFullManifest},
            {u"preview.png"_s, png()},
            {u"fonts/F.ttf"_s, kFont},
            {u"icons/play.svg"_s, kSvg}};
}

ZipBuilder fullZip(const QString& prefix = {}) {
    ZipBuilder zip;
    for (const auto& [path, data] : fullFiles()) {
        zip.add(prefix + path, data);
    }
    return zip;
}

void writeArchive(const QString& path, const ZipBuilder& zip) {
    writeFile(path, zip.build());
}

void verifyFullSkin(const Skin& skin) {
    QCOMPARE(skin.metadata.name, QStringLiteral("Mine"));
    QCOMPARE(skin.metadata.license, QStringLiteral("MIT"));
    QCOMPARE(skin.tokens.accent, QColor(255, 0, 0));
    QCOMPARE(skin.tokens.cornerRadius, ThemeTokens{}.cornerRadius); // untouched token = default
    QCOMPARE(skin.preview, png());
    QCOMPARE(skin.fonts.size(), 1);
    QCOMPARE(skin.fonts[0].path, QStringLiteral("fonts/F.ttf"));
    QCOMPARE(skin.fonts[0].data, kFont);
    QCOMPARE(skin.icons.size(), 1);
    QCOMPARE(skin.icons[0].name, QStringLiteral("play"));
    QCOMPARE(skin.icons[0].svg, kSvg);
}

} // namespace

void TestSkinLoader::builtinSkinLoads() {
    SkinCatalog catalog(kBuiltinDir, {});
    catalog.rescan();
    QCOMPARE(catalog.skins().size(), kBuiltinCount);
    const auto info = catalog.find(u"pulse-glass-dark"_s);
    QVERIFY(info);
    QVERIFY(info->valid());
    QVERIFY(info->builtin);

    QString error;
    const auto skin = catalog.load(u"pulse-glass-dark"_s, &error);
    QVERIFY2(skin, qPrintable(error));
    QVERIFY(skin->tokens == ThemeTokens{});

    const auto resolved = catalog.resolve(u"pulse-glass-dark"_s);
    QVERIFY(!resolved.fallback);
    QCOMPARE(resolved.skin.id, QStringLiteral("pulse-glass-dark"));
}

namespace {

/// @p tint painted over an opaque @p backdrop.
QColor over(const QColor& tint, const QColor& backdrop) {
    const double a = tint.alphaF();
    return QColor::fromRgbF(tint.redF() * a + backdrop.redF() * (1 - a),
                            tint.greenF() * a + backdrop.greenF() * (1 - a),
                            tint.blueF() * a + backdrop.blueF() * (1 - a));
}

double luminance(const QColor& c) {
    const auto channel = [](double v) {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

/// WCAG contrast ratio of @p fg (painted over @p bg when translucent) against opaque @p bg.
double contrast(const QColor& fg, const QColor& bg) {
    const double a = luminance(over(fg, bg)) + 0.05;
    const double b = luminance(bg) + 0.05;
    return std::max(a, b) / std::min(a, b);
}

} // namespace

void TestSkinLoader::shippedSkinsAreValidAndDistinct() {
    SkinCatalog catalog(kBuiltinDir, {});
    catalog.rescan();
    const QStringList ids = {u"pulse-glass-dark"_s, u"pulse-neon"_s, u"pulse-light"_s,
                             u"pulse-retro"_s};
    QCOMPARE(catalog.skins().size(), kBuiltinCount);
    QCOMPARE(ids.size(), kBuiltinCount);

    QSet<QString> names;
    QList<ThemeTokens> allTokens;
    for (const QString& id : ids) {
        QString error;
        const auto skin = catalog.load(id, &error);
        QVERIFY2(skin, qPrintable(id + ": " + error));
        QVERIFY(skin->builtin);
        QVERIFY2(!skin->metadata.description.isEmpty(), qPrintable(id));
        QCOMPARE(skin->metadata.license, u"GPL-3.0-or-later"_s);
        QVERIFY2(!skin->preview.isEmpty(), qPrintable(id + ": no preview"));
        QVERIFY2(!names.contains(skin->metadata.name), qPrintable(id));
        names.insert(skin->metadata.name);
        for (const ThemeTokens& other : allTokens) {
            QVERIFY2(!(other == skin->tokens), qPrintable(id + ": same tokens as another skin"));
        }
        allTokens.append(skin->tokens);

        // Text must stay readable. The opaque tint is what is used without blur / with "reduce
        // transparency": it must hold on any wallpaper. The glass tint sits over a blurred
        // wallpaper we do not know: a mid-grey one is the reference.
        const ThemeTokens& t = skin->tokens;
        const QColor midGrey(128, 128, 128);
        const QList<std::pair<QColor, double>> surfaces = {{over(t.solidTint, Qt::black), 1.0},
                                                           {over(t.solidTint, Qt::white), 1.0},
                                                           {over(t.glassTint, midGrey), 0.6}};
        for (const auto& [surface, relax] : surfaces) {
            QVERIFY2(contrast(t.text, surface) >= 7.0 * relax, qPrintable(id + ": text contrast"));
            QVERIFY2(contrast(t.textMuted, surface) >= 4.5 * relax,
                     qPrintable(id + ": muted contrast"));
            if (relax == 1.0) { // accent and danger: only on the opaque surface
                QVERIFY2(contrast(t.accent, surface) >= 3.0, qPrintable(id + ": accent contrast"));
                QVERIFY2(contrast(t.danger, surface) >= 3.0, qPrintable(id + ": danger contrast"));
            }
        }
    }
    // The default skin is the compiled-in one (also checked in test_themetokens).
    QVERIFY(catalog.load(u"pulse-glass-dark"_s)->tokens == ThemeTokens{});
}

void TestSkinLoader::shippedSkinsAreReadable() {
    // What a skin looks like is data: the previews must be real images of a sensible size, and
    // the retro skin's icons are real names the UI uses.
    SkinCatalog catalog(kBuiltinDir, {});
    catalog.rescan();
    for (const SkinInfo& info : catalog.skins()) {
        QVERIFY2(info.valid(), qPrintable(info.id + ": " + info.error));
        QVERIFY2(info.hasPreview, qPrintable(info.id));
        QImage image;
        QVERIFY2(image.loadFromData(catalog.loadPreview(info.id).value_or(QByteArray())),
                 qPrintable(info.id));
        QVERIFY2(image.width() >= 160 && image.height() >= 100, qPrintable(info.id));
        QVERIFY2(image.width() <= 640 && image.height() <= 400, qPrintable(info.id));
    }
    const auto retro = catalog.load(u"pulse-retro"_s);
    QVERIFY(retro);
    QCOMPARE(retro->icons.size(), 6);
    QCOMPARE(retro->tokens.cornerRadius, 0);
    // the retro skin arranges the player differently (volume and balance above the position bar);
    // the other three keep the default arrangement.
    QCOMPARE(retro->layout.zones,
             (QStringList{u"display"_s, u"levels"_s, u"seek"_s, u"controls"_s}));
    QVERIFY(retro->layout != pulse::skins::PlayerLayout{});
    for (const QString& id : {u"pulse-glass-dark"_s, u"pulse-neon"_s, u"pulse-light"_s}) {
        const auto other = catalog.load(id);
        QVERIFY(other);
        QVERIFY2(other->layout == pulse::skins::PlayerLayout{}, qPrintable(id));
    }
}

void TestSkinLoader::skinTemplateIsValid() {
    // docs/skin-template/my-skin is what SKINS.md tells people to copy: it must load as-is and
    // describe the default look.
    SkinCatalog catalog({}, QStringLiteral(PULSE_SOURCE_DIR "/docs/skin-template"));
    catalog.rescan();
    QCOMPARE(catalog.skins().size(), 1);
    QString error;
    const auto skin = catalog.load(u"my-skin"_s, &error);
    QVERIFY2(skin, qPrintable(error));
    QVERIFY(skin->tokens == ThemeTokens{});
    QVERIFY(skin->layout == pulse::skins::PlayerLayout{});
    QCOMPARE(skin->icons.size(), 1);
}

void TestSkinLoader::folderSkinLoadsWithItsAssets() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFolderSkin(dir.path(), u"mine"_s, fullFiles());
    QString error;
    const auto skin =
        pulse::skins::loadSkinFromLocation(dir.filePath(u"mine"_s), u"mine"_s, false, &error);
    QVERIFY2(skin, qPrintable(error));
    QVERIFY(!skin->builtin);
    verifyFullSkin(*skin);
}

void TestSkinLoader::archiveSkinLoadsWithItsAssets() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeArchive(dir.filePath(u"mine.pulseskin"_s), fullZip());
    QString error;
    const auto skin = pulse::skins::loadSkinFromLocation(dir.filePath(u"mine.pulseskin"_s),
                                                         u"mine"_s, false, &error);
    QVERIFY2(skin, qPrintable(error));
    verifyFullSkin(*skin);
}

void TestSkinLoader::archiveWithOneTopLevelFolderLoads() {
    // What "zip this folder" produces.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ZipBuilder zip = fullZip(u"mine/"_s);
    zip.add(u"__MACOSX/junk"_s, "x", 0);
    writeArchive(dir.filePath(u"mine.pulseskin"_s), zip);
    QString error;
    const auto skin = pulse::skins::loadSkinFromLocation(dir.filePath(u"mine.pulseskin"_s),
                                                         u"mine"_s, false, &error);
    QVERIFY2(skin, qPrintable(error));
    verifyFullSkin(*skin);
}

void TestSkinLoader::archiveLayoutProblems() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QString error;
    {
        ZipBuilder zip;
        zip.add(u"readme.txt"_s, "no manifest", 0);
        writeArchive(dir.filePath(u"a.pulseskin"_s), zip);
        QVERIFY(!pulse::skins::openSkinPackage(dir.filePath(u"a.pulseskin"_s), &error));
        QVERIFY2(error.contains(u"skin.json"_s), qPrintable(error));
    }
    {
        ZipBuilder zip;
        zip.add(u"one/skin.json"_s, manifest()).add(u"two/skin.json"_s, manifest());
        writeArchive(dir.filePath(u"b.pulseskin"_s), zip);
        QVERIFY(!pulse::skins::openSkinPackage(dir.filePath(u"b.pulseskin"_s), &error));
        QVERIFY2(error.contains(u"more than one"_s), qPrintable(error));
    }
    {
        // A nested manifest two levels down is not looked for.
        ZipBuilder zip;
        zip.add(u"a/b/skin.json"_s, manifest());
        writeArchive(dir.filePath(u"c.pulseskin"_s), zip);
        QVERIFY(!pulse::skins::openSkinPackage(dir.filePath(u"c.pulseskin"_s), &error));
    }
    // Wrong extension / not a skin at all.
    writeFile(dir.filePath(u"d.zip"_s), fullZip().build());
    QVERIFY(!pulse::skins::openSkinPackage(dir.filePath(u"d.zip"_s), &error));
    QVERIFY(!pulse::skins::openSkinPackage(dir.filePath(u"missing"_s), &error));
}

void TestSkinLoader::scanListsUserSkins() {
    QTemporaryDir user;
    QVERIFY(user.isValid());
    writeFolderSkin(user.path(), u"folder-skin"_s, fullFiles());
    writeArchive(user.filePath(u"zipped.pulseskin"_s), fullZip());

    SkinCatalog catalog(kBuiltinDir, user.path());
    catalog.rescan();
    QStringList ids;
    for (const auto& info : catalog.skins()) {
        ids.push_back(info.id);
        QVERIFY2(info.valid(), qPrintable(info.id + ": " + info.error));
    }
    QCOMPARE(ids.size(), kBuiltinCount + 2);
    QCOMPARE(ids.mid(kBuiltinCount), (QStringList{u"folder-skin"_s, u"zipped"_s}));
    QVERIFY(ids.contains(u"pulse-glass-dark"_s));
    QVERIFY(catalog.find(u"zipped"_s)->builtin == false);
    QVERIFY(catalog.load(u"zipped"_s));

    // A user's folder that does not exist is simply empty.
    SkinCatalog none(kBuiltinDir, user.filePath(u"nope"_s));
    none.rescan();
    QCOMPARE(none.skins().size(), kBuiltinCount);
}

void TestSkinLoader::previewIsReadWithoutTheOtherAssets() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFolderSkin(dir.path(), u"full"_s, fullFiles());
    writeFolderSkin(dir.path(), u"plain"_s, {{u"skin.json"_s, manifest()}});
    // The manifest names a font that is not there: the skin cannot be loaded, but a list only
    // needs its preview.
    writeFolderSkin(dir.path(), u"nofont"_s,
                    {{u"skin.json"_s, kFullManifest}, {u"preview.png"_s, png(4)}});
    writeArchive(dir.filePath(u"zipped.pulseskin"_s), fullZip());

    SkinCatalog catalog({}, dir.path());
    catalog.rescan();

    const auto full = catalog.find(u"full"_s);
    QVERIFY(full && full->valid());
    QVERIFY(full->hasPreview);
    QCOMPARE(full->tokens.accent, QColor(255, 0, 0));
    QVERIFY(!catalog.find(u"plain"_s)->hasPreview);

    QString error;
    QCOMPARE(catalog.loadPreview(u"full"_s, &error), png());
    QCOMPARE(catalog.loadPreview(u"zipped"_s, &error), png());
    QCOMPARE(catalog.loadPreview(u"nofont"_s, &error), png(4));
    QVERIFY(!catalog.load(u"nofont"_s));

    QVERIFY(!catalog.loadPreview(u"plain"_s, &error));
    QVERIFY(error.contains(u"no preview"_s));
    QVERIFY(!catalog.loadPreview(u"missing"_s, &error));
    QVERIFY(error.contains(u"no skin named"_s));
}

void TestSkinLoader::builtinIdWinsOverUserSkin() {
    QTemporaryDir user;
    QVERIFY(user.isValid());
    writeFolderSkin(user.path(), u"pulse-glass-dark"_s,
                    {{u"skin.json"_s, manifest(R"("tokens": {"colors": {"accent": "#00ff00"}})")}});
    SkinCatalog catalog(kBuiltinDir, user.path());
    catalog.rescan();
    QCOMPARE(catalog.skins().size(), kBuiltinCount);
    QVERIFY(catalog.find(u"pulse-glass-dark"_s)->builtin);
    QCOMPARE(catalog.load(u"pulse-glass-dark"_s)->tokens.accent, ThemeTokens{}.accent);
}

void TestSkinLoader::unusableEntriesAreIgnoredOrReported() {
    QTemporaryDir user;
    QVERIFY(user.isValid());
    writeFolderSkin(user.path(), u"good"_s, fullFiles());
    writeFolderSkin(user.path(), u"no-manifest"_s, {{u"readme.txt"_s, "hi"}});
    writeFolderSkin(user.path(), u"bad-json"_s, {{u"skin.json"_s, "{ nope"}});
    writeFolderSkin(
        user.path(), u"bad-token"_s,
        {{u"skin.json"_s, manifest(R"("tokens": {"metrics": {"cornerRadius": 999}})")}});
    writeFolderSkin(user.path(), u"future"_s,
                    {{u"skin.json"_s, R"({"schemaVersion": 9, "name": "F", "tokens": {}})"}});
    writeFolderSkin(user.path(), u"bad id"_s, fullFiles());  // space: not a valid id
    writeFolderSkin(user.path(), u".hidden"_s, fullFiles()); // leading dot
    writeFile(user.filePath(u"stray.txt"_s), "x");           // not a skin
    writeFile(user.filePath(u"notes.zip"_s), fullZip().build());
    writeFile(user.filePath(u"broken.pulseskin"_s), "this is not a zip");

    SkinCatalog catalog(kBuiltinDir, user.path());
    catalog.rescan();
    QCOMPARE(catalog.skins().size(),
             kBuiltinCount + 6); // built-in + good + 5 unusable + broken archive
    for (const QString& id :
         {u"no-manifest"_s, u"bad-json"_s, u"bad-token"_s, u"future"_s, u"broken"_s}) {
        const auto info = catalog.find(id);
        QVERIFY2(info, qPrintable(id));
        QVERIFY2(!info->valid(), qPrintable(id));
        QVERIFY(!info->error.isEmpty());
        QString error;
        QVERIFY(!catalog.load(id, &error));
        QCOMPARE(error, info->error);
    }
    QVERIFY(catalog.find(u"good"_s)->valid());
    QVERIFY(!catalog.find(u"bad id"_s));
    QVERIFY(!catalog.find(u".hidden"_s));
    QVERIFY(!catalog.find(u"stray"_s));
}

void TestSkinLoader::resolveFallsBackToTheDefault() {
    QTemporaryDir user;
    QVERIFY(user.isValid());
    writeFolderSkin(user.path(), u"bad-json"_s, {{u"skin.json"_s, "{ nope"}});
    writeFolderSkin(user.path(), u"missing-font"_s,
                    {{u"skin.json"_s, manifest(R"("assets": {"fonts": ["nope.ttf"]})")}});
    SkinCatalog catalog(kBuiltinDir, user.path());
    catalog.rescan();

    for (const QString& id : {u"does-not-exist"_s, u"bad-json"_s, u"missing-font"_s, u"../../etc"_s,
                              u""_s, u"/abs"_s}) {
        const auto resolved = catalog.resolve(id);
        QVERIFY2(resolved.fallback, qPrintable(id));
        QVERIFY2(!resolved.reason.isEmpty(), qPrintable(id));
        QCOMPARE(resolved.skin.id, QStringLiteral("pulse-glass-dark"));
        QVERIFY(resolved.skin.tokens == ThemeTokens{});
    }
}

void TestSkinLoader::resolveSurvivesAMissingBuiltinSkin() {
    QTemporaryDir empty;
    QVERIFY(empty.isValid());
    SkinCatalog catalog(empty.path(), {});
    catalog.rescan();
    const auto resolved = catalog.resolve(u"anything"_s);
    QVERIFY(resolved.fallback);
    QCOMPARE(resolved.skin.id, QStringLiteral("pulse-glass-dark"));
    QCOMPARE(resolved.skin.metadata.name, QStringLiteral("Pulse Glass Dark"));
    QVERIFY(resolved.skin.tokens == ThemeTokens{});
}

void TestSkinLoader::badAssetsAreRejected_data() {
    QTest::addColumn<QByteArray>("manifest");
    QTest::addColumn<QString>("file");
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<QString>("fragment");

    const auto svgCase = [](const char* row, const QByteArray& svg, const char* fragment) {
        QTest::newRow(row) << manifest(R"("assets": {"icons": {"x": "x.svg"}})") << "x.svg" << svg
                           << fragment;
    };
    svgCase("svg-script",
            R"(<svg xmlns="http://www.w3.org/2000/svg"><script>alert(1)</script></svg>)", "script");
    svgCase("svg-foreignObject",
            R"(<svg xmlns="http://www.w3.org/2000/svg"><foreignObject/></svg>)", "foreignObject");
    svgCase("svg-image",
            R"(<svg xmlns="http://www.w3.org/2000/svg"><image href="http://x/y.png"/></svg>)",
            "image");
    svgCase(
        "svg-external-href",
        R"(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"><use xlink:href="other.svg#a"/></svg>)",
        "same file");
    svgCase("svg-onload", R"svg(<svg xmlns="http://www.w3.org/2000/svg" onload="x()"/>)svg",
            "event");
    svgCase("svg-dtd",
            R"(<!DOCTYPE svg [<!ENTITY a "b">]><svg xmlns="http://www.w3.org/2000/svg"/>)", "DTD");
    svgCase("svg-not-svg", R"(<html/>)", "<svg>");
    svgCase("svg-malformed", R"(<svg><path></svg>)", "");
    svgCase("svg-empty", "", "");
    svgCase("svg-too-large", "<svg>" + QByteArray(pulse::skins::kMaxIconBytes, ' ') + "</svg>",
            "too large");

    QTest::newRow("font-not-a-font") << manifest(R"("assets": {"fonts": ["f.ttf"]})") << "f.ttf"
                                     << QByteArray("MZ not a font at all") << "TrueType";
    QTest::newRow("font-collection") << manifest(R"("assets": {"fonts": ["f.ttf"]})") << "f.ttf"
                                     << QByteArray("ttcf") + QByteArray(64, 'x') << "TrueType";
    QTest::newRow("font-too-large")
        << manifest(R"("assets": {"fonts": ["f.ttf"]})") << "f.ttf"
        << kFont + QByteArray(pulse::skins::kMaxFontBytes, 'x') << "too large";
    QTest::newRow("preview-not-png")
        << manifest(R"("preview": "p.png")") << "p.png" << QByteArray("GIF89a....") << "PNG";
    QTest::newRow("preview-truncated-png")
        << manifest(R"("preview": "p.png")") << "p.png" << png().left(30) << "PNG";
    QTest::newRow("preview-huge-dimensions")
        << manifest(R"("preview": "p.png")") << "p.png" << png(pulse::skins::kMaxPreviewPixels + 1)
        << "pixels";
}

void TestSkinLoader::badAssetsAreRejected() {
    QFETCH(QByteArray, manifest);
    QFETCH(QString, file);
    QFETCH(QByteArray, content);
    QFETCH(QString, fragment);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFolderSkin(dir.path(), u"s"_s, {{u"skin.json"_s, manifest}, {file, content}});

    QString error;
    QVERIFY(!pulse::skins::loadSkinFromLocation(dir.filePath(u"s"_s), u"s"_s, false, &error));
    QVERIFY2(error.contains(file), qPrintable(error));
    QVERIFY2(error.contains(fragment), qPrintable(error));

    // The same files inside an archive are refused the same way.
    ZipBuilder zip;
    zip.add(u"skin.json"_s, manifest).add(file, content);
    writeArchive(dir.filePath(u"s.pulseskin"_s), zip);
    QVERIFY(
        !pulse::skins::loadSkinFromLocation(dir.filePath(u"s.pulseskin"_s), u"s"_s, false, &error));
    QVERIFY2(error.contains(file), qPrintable(error));
}

void TestSkinLoader::symlinkLeavingTheSkinIsRefused() {
#ifdef Q_OS_WIN
    QSKIP("symbolic links need privileges on Windows");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(dir.filePath(u"outside/secret.svg"_s), kSvg);
    writeFolderSkin(dir.path(), u"s"_s,
                    {{u"skin.json"_s, manifest(R"("assets": {"icons": {"x": "icons/x.svg"}})")}});
    QDir().mkpath(dir.filePath(u"s/icons"_s));
    QVERIFY(QFile::link(dir.filePath(u"outside/secret.svg"_s), dir.filePath(u"s/icons/x.svg"_s)));

    QString error;
    QVERIFY(!pulse::skins::loadSkinFromLocation(dir.filePath(u"s"_s), u"s"_s, false, &error));
    QVERIFY2(error.contains(u"x.svg"_s), qPrintable(error));

    // A link that stays inside the skin is fine.
    QVERIFY(QFile::remove(dir.filePath(u"s/icons/x.svg"_s)));
    writeFile(dir.filePath(u"s/icons/real.svg"_s), kSvg);
    QVERIFY(QFile::link(dir.filePath(u"s/icons/real.svg"_s), dir.filePath(u"s/icons/x.svg"_s)));
    QVERIFY2(pulse::skins::loadSkinFromLocation(dir.filePath(u"s"_s), u"s"_s, false, &error),
             qPrintable(error));
#endif
}

void TestSkinLoader::hostileArchiveIsRefused() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ZipBuilder zip = fullZip();
    zip.add(u"../../.config/autostart/evil.desktop"_s, "[Desktop Entry]", 0);
    writeArchive(dir.filePath(u"evil.pulseskin"_s), zip);
    QString error;
    QVERIFY(!pulse::skins::loadSkinFromLocation(dir.filePath(u"evil.pulseskin"_s), u"evil"_s, false,
                                                &error));
    QVERIFY2(error.contains(u"unsafe"_s), qPrintable(error));

    // And nothing was written anywhere.
    QVERIFY(!QFileInfo::exists(dir.filePath(u"../../.config/autostart/evil.desktop"_s)));
}

void TestSkinLoader::defaultUserDirIsUnderTheDataFolder() {
    QStandardPaths::setTestModeEnabled(true);
    const QString path = SkinCatalog::defaultUserDir();
    QVERIFY(!path.isEmpty());
    QVERIFY2(path.endsWith(u"/pulse/skins"_s) || path.endsWith(u"/PULSE/skins"_s),
             qPrintable(path));
    QStandardPaths::setTestModeEnabled(false);
}

QTEST_GUILESS_MAIN(TestSkinLoader)
#include "test_skinloader.moc"
