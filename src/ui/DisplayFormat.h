#pragma once

#include <QObject>
#include <QString>

#include <QtQml/qqmlregistration.h>

namespace pulse::ui {

/// Number-to-text rules of the player display, kept out of QML so they can be unit-tested.
/// Words ("Stereo", "kbps"…) stay in QML, where `qsTr` re-translates them when the language
/// changes; only locale-independent number formatting lives here.
class DisplayFormat : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit DisplayFormat(QObject* parent = nullptr) : QObject(parent) {}

    /// Text of the digital clock for a track of @p duration seconds at @p position.
    ///
    /// Elapsed: `m:ss`-style with minutes always two digits (`03:07`), `h:mm:ss` from one hour
    /// (`1:02:03`); seconds are truncated, so the clock never runs ahead of the sound. Remaining:
    /// the same preceded by a minus sign, rounded *up* (`-03:25` at the start of a 3:24.4 track,
    /// `-00:00` only at the very end), or `--:--` when the length is unknown (@p duration <= 0).
    /// Negative, NaN and infinite inputs are treated as 0.
    Q_INVOKABLE static QString clock(double position, double duration, bool remaining);

    /// Sample rate in kHz as shown in the info line: `44100` → `44.1`, `48000` → `48`,
    /// `22050` → `22.05`; at most three decimals, no trailing zeros, always a dot. Empty when
    /// @p hertz is not positive.
    Q_INVOKABLE static QString kilohertz(int hertz);
};

} // namespace pulse::ui
