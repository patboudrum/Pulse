#include "settings/EqualizerPresets.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace pulse::settings {

namespace {

constexpr int kFormatVersion = 1;

// Bands:                       60  170  310  600   1k   3k   6k  12k  14k  16k
//
// Written for this player (not copied from another one) as moderate shapes: the top three bands
// are close together, so their boosts add up (ADR-0021); none goes above +8 dB, and the preamp is
// left at 0 (AUTO takes care of the headroom). Names are translated in `EqualizerModule.qml`.
const std::array<BuiltInPreset, 12> kBuiltIn = {{
    {"flat", {0.0, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}}},
    {"rock", {0.0, {4, 3, 1, -2, -3, 0, 3, 4, 4, 4}}},
    {"pop", {0.0, {-1, 2, 4, 4, 2, 0, -1, -1, -1, -1}}},
    {"jazz", {0.0, {2, 1, 0, 2, -1, -1, 0, 1, 2, 2}}},
    {"classical", {0.0, {3, 2, 1, 1, 0, 0, 0, 1, 2, 3}}},
    {"dance", {0.0, {6, 5, 2, 0, -1, -2, 0, 3, 4, 4}}},
    {"hiphop", {0.0, {6, 5, 3, 1, -1, -1, 1, 0, 1, 2}}},
    {"acoustic", {0.0, {3, 3, 2, 1, 1, 1, 2, 3, 3, 2}}},
    {"bass", {0.0, {8, 6, 4, 2, 0, 0, 0, 0, 0, 0}}},
    {"treble", {0.0, {0, 0, 0, 0, 0, 1, 3, 5, 6, 6}}},
    {"vocal", {0.0, {-2, -2, -1, 1, 3, 4, 3, 1, 0, -1}}},
    {"loudness", {0.0, {6, 4, 0, -1, -1, 0, 1, 3, 4, 4}}},
}};

double clampedDb(double db) {
    return std::isfinite(db) ? std::clamp(db, -kEqualizerMaxDb, kEqualizerMaxDb) : 0.0;
}

/// Parses one entry of the file; empty when it is not a valid preset.
std::optional<std::pair<QString, EqualizerPreset>> parseEntry(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    const QString name =
        UserPresetStore::cleanName(object.value(QStringLiteral("name")).toString());
    const QJsonValue bands = object.value(QStringLiteral("bands"));
    if (name.isEmpty() || !bands.isArray() || bands.toArray().size() != kEqualizerBandCount) {
        return std::nullopt;
    }
    EqualizerPreset preset;
    preset.preampDb = clampedDb(object.value(QStringLiteral("preamp")).toDouble(0.0));
    const QJsonArray array = bands.toArray();
    for (int i = 0; i < kEqualizerBandCount; ++i) {
        preset.bandsDb[static_cast<std::size_t>(i)] = clampedDb(array.at(i).toDouble(0.0));
    }
    return std::pair{name, preset};
}

} // namespace

std::span<const BuiltInPreset> builtInEqualizerPresets() {
    return kBuiltIn;
}

std::optional<EqualizerPreset> builtInEqualizerPreset(const QString& id) {
    for (const BuiltInPreset& entry : kBuiltIn) {
        if (id == QLatin1StringView(entry.id)) {
            return entry.preset;
        }
    }
    return std::nullopt;
}

UserPresetStore::UserPresetStore(QString filePath) : m_filePath(std::move(filePath)) {
    load();
}

QString UserPresetStore::cleanName(const QString& name) {
    // simplified(): control characters such as tab and newline count as white space and are
    // collapsed with it; the other control characters are removed.
    QString clean = name.simplified();
    clean.removeIf([](QChar c) { return c.category() == QChar::Other_Control; });
    clean = clean.trimmed();
    if (clean.size() > kMaxNameLength) {
        clean.truncate(kMaxNameLength);
        // Do not leave half of a surrogate pair at the end.
        if (clean.back().isHighSurrogate()) {
            clean.chop(1);
        }
        clean = clean.trimmed();
    }
    return clean;
}

QStringList UserPresetStore::names() const {
    QStringList out;
    out.reserve(m_entries.size());
    for (const Entry& entry : m_entries) {
        out.append(entry.name);
    }
    std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
        const int order = a.compare(b, Qt::CaseInsensitive);
        return order != 0 ? order < 0 : a < b;
    });
    return out;
}

qsizetype UserPresetStore::indexOf(const QString& name) const {
    const QString wanted = cleanName(name).toCaseFolded();
    if (wanted.isEmpty()) {
        return -1;
    }
    for (qsizetype i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].name.toCaseFolded() == wanted) {
            return i;
        }
    }
    return -1;
}

QString UserPresetStore::findName(const QString& name) const {
    const qsizetype index = indexOf(name);
    return index < 0 ? QString() : m_entries[index].name;
}

std::optional<EqualizerPreset> UserPresetStore::preset(const QString& name) const {
    const qsizetype index = indexOf(name);
    if (index < 0) {
        return std::nullopt;
    }
    return m_entries[index].preset;
}

UserPresetStore::SaveResult UserPresetStore::save(const QString& name,
                                                  const EqualizerPreset& preset) {
    const QString clean = cleanName(name);
    if (clean.isEmpty()) {
        return SaveResult::InvalidName;
    }
    EqualizerPreset safe = preset;
    safe.preampDb = clampedDb(safe.preampDb);
    for (double& gain : safe.bandsDb) {
        gain = clampedDb(gain);
    }

    const qsizetype index = indexOf(clean);
    if (index < 0 && m_entries.size() >= kMaxPresets) {
        return SaveResult::TooMany;
    }
    const QList<Entry> before = m_entries;
    if (index >= 0) {
        m_entries[index] = {clean, safe}; // takes the new spelling of the name
    } else {
        m_entries.append({clean, safe});
    }
    if (!write()) {
        m_entries = before;
        return SaveResult::WriteFailed;
    }
    return index >= 0 ? SaveResult::Replaced : SaveResult::Added;
}

bool UserPresetStore::remove(const QString& name) {
    const qsizetype index = indexOf(name);
    if (index < 0) {
        return false;
    }
    const QList<Entry> before = m_entries;
    m_entries.removeAt(index);
    if (!write()) {
        m_entries = before;
        return false;
    }
    return true;
}

void UserPresetStore::load() {
    m_entries.clear();
    if (m_filePath.isEmpty() || !QFileInfo::exists(m_filePath)) {
        return;
    }
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Equalizer presets: cannot read" << m_filePath << file.errorString();
        return;
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    file.close();
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        // Keep the user's text for them to recover, and start again from an empty list.
        const QString bad = m_filePath + QStringLiteral(".bad");
        QFile::remove(bad);
        qWarning() << "Equalizer presets: unreadable file" << m_filePath << "moved to" << bad;
        QFile::rename(m_filePath, bad);
        return;
    }
    const QJsonArray presets = document.object().value(QStringLiteral("presets")).toArray();
    for (const QJsonValue& value : presets) {
        if (m_entries.size() >= kMaxPresets) {
            break;
        }
        const auto parsed = parseEntry(value);
        if (!parsed) {
            continue;
        }
        const qsizetype existing = indexOf(parsed->first);
        if (existing >= 0) {
            m_entries[existing] = {parsed->first, parsed->second}; // the later one wins
        } else {
            m_entries.append({parsed->first, parsed->second});
        }
    }
}

bool UserPresetStore::write() const {
    if (m_filePath.isEmpty()) {
        return true; // memory only
    }
    QJsonArray presets;
    for (const Entry& entry : m_entries) {
        QJsonArray bands;
        for (const double gain : entry.preset.bandsDb) {
            bands.append(gain);
        }
        presets.append(QJsonObject{{QStringLiteral("name"), entry.name},
                                   {QStringLiteral("preamp"), entry.preset.preampDb},
                                   {QStringLiteral("bands"), bands}});
    }
    const QJsonObject root{{QStringLiteral("version"), kFormatVersion},
                           {QStringLiteral("presets"), presets}};

    if (!QDir().mkpath(QFileInfo(m_filePath).absolutePath())) {
        qWarning() << "Equalizer presets: cannot create the folder of" << m_filePath;
        return false;
    }
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "Equalizer presets: cannot write" << m_filePath << file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        qWarning() << "Equalizer presets: cannot write" << m_filePath << file.errorString();
        return false;
    }
    return true;
}

} // namespace pulse::settings
