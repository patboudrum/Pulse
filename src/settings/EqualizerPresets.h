#pragma once

#include "settings/Settings.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <array>
#include <optional>
#include <span>

namespace pulse::settings {

/// A named equaliser curve: the preamp and the ten band gains, in dB. (The switches ON and AUTO
/// belong to the user, not to a preset.)
struct EqualizerPreset {
    double preampDb = 0.0;
    std::array<double, kEqualizerBandCount> bandsDb = {};

    friend bool operator==(const EqualizerPreset&, const EqualizerPreset&) = default;
};

/// A preset shipped with the application. @p id is stable and language-independent ("rock");
/// the display name is a translated string that lives in QML, where `qsTr` retranslates it when
/// the language changes.
struct BuiltInPreset {
    const char* id;
    EqualizerPreset preset;
};

/// The presets shipped with the application, in display order ("flat" first). All within the
/// interface's +/- 12 dB.
[[nodiscard]] std::span<const BuiltInPreset> builtInEqualizerPresets();
/// The built-in preset with this id, if any.
[[nodiscard]] std::optional<EqualizerPreset> builtInEqualizerPreset(const QString& id);

/// The user's own presets, kept in a JSON file next to the preferences.
///
/// ```
/// { "version": 1, "presets": [ { "name": "My rock", "preamp": -2.0, "bands": [ ten numbers ] } ] }
/// ```
///
/// Like `Settings`, the file is never trusted: a malformed entry is dropped, a malformed file is
/// renamed `*.bad` and replaced by an empty list. Names are unique ignoring case; saving under an
/// existing name replaces that preset. The file is rewritten as a whole, atomically, at every
/// change (a handful of presets, changed by hand).
///
/// Not a QObject: the equaliser controller owns the notifications.
class UserPresetStore {
public:
    static constexpr int kMaxNameLength = 40;
    static constexpr int kMaxPresets = 200;

    enum class SaveResult {
        Added,       ///< a new preset
        Replaced,    ///< an existing preset of that name (any case) was overwritten
        InvalidName, ///< empty once cleaned up
        TooMany,     ///< `kMaxPresets` reached
        WriteFailed, ///< the file could not be written; nothing changed
    };

    /// @param filePath JSON file to read and write; empty keeps the presets in memory only (tests).
    explicit UserPresetStore(QString filePath = {});

    [[nodiscard]] QString filePath() const { return m_filePath; }

    /// The name as it will be stored: whitespace collapsed and trimmed, control characters
    /// dropped, cut to `kMaxNameLength`. Empty when nothing is left.
    [[nodiscard]] static QString cleanName(const QString& name);

    /// The names, sorted for display (case-insensitive).
    [[nodiscard]] QStringList names() const;
    /// The name as stored, matching @p name ignoring case and clean-up; empty when absent.
    [[nodiscard]] QString findName(const QString& name) const;
    [[nodiscard]] std::optional<EqualizerPreset> preset(const QString& name) const;

    /// Saves @p preset under @p name (see `cleanName`), replacing a preset of the same name.
    SaveResult save(const QString& name, const EqualizerPreset& preset);
    /// Removes the preset of that name (any case). False when there is none or the file could
    /// not be written (nothing changed).
    bool remove(const QString& name);

private:
    struct Entry {
        QString name;
        EqualizerPreset preset;
    };
    void load();
    [[nodiscard]] bool write() const;
    [[nodiscard]] qsizetype indexOf(const QString& name) const;

    QString m_filePath;
    QList<Entry> m_entries;
};

} // namespace pulse::settings
