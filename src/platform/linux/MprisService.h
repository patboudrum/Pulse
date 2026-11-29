#pragma once

#include "platform/MediaSession.h"

#include <QString>

namespace pulse::platform {

class MprisRootAdaptor;
class MprisPlayerAdaptor;

/// PULSE as an MPRIS2 media player (the freedesktop standard that KDE Plasma's media widget, KDE
/// Connect, GNOME's shell, `playerctl`, the media keys of most desktops and Bluetooth headsets'
/// buttons talk to): `org.mpris.MediaPlayer2` and `org.mpris.MediaPlayer2.Player` at
/// `/org/mpris/MediaPlayer2`, over Qt D-Bus alone.
///
/// The bus name is `org.mpris.MediaPlayer2.pulse`; when another PULSE already owns it, the standard
/// `….pulse.instance<pid>` is used instead. Without a session bus nothing is served and `active()`
/// says so. Changes of the state are sent as `PropertiesChanged` (only what changed; `Position`
/// never, as the standard asks) and a jump of the position as `Seeked`. Not served: the track list
/// and playlists (`HasTrackList` is false), full screen, a playback rate other than 1.
class MprisService : public MediaSession {
    Q_OBJECT

public:
    /// @p desktopEntry is the name of the application's `.desktop` file without its extension (the
    /// panel finds the icon and the window with it). @p busName overrides the name served (for the
    /// tests; empty: `org.mpris.MediaPlayer2.pulse` and its fallback).
    explicit MprisService(QString desktopEntry = QStringLiteral("pulse"), QString busName = {},
                          QObject* parent = nullptr);
    ~MprisService() override;

    [[nodiscard]] bool active() const override;
    void setState(const MediaSessionState& state) override;
    void setPosition(qint64 us) override;
    void announceSeek(qint64 us) override;

    /// The name served on the bus (empty when `!active()`).
    [[nodiscard]] QString serviceName() const;
    /// The object path of the track @p id, as clients see it as `mpris:trackid`.
    [[nodiscard]] static QString trackPath(const QString& id);

private:
    friend class MprisRootAdaptor;
    friend class MprisPlayerAdaptor;

    void sendPropertiesChanged(const QString& interface, const QVariantMap& changed) const;

    QString m_desktopEntry;
    QString m_service;
    MediaSessionState m_state;
    qint64 m_position = 0;
    QObject* m_object = nullptr;
    MprisRootAdaptor* m_rootAdaptor = nullptr;
    MprisPlayerAdaptor* m_playerAdaptor = nullptr;
};

} // namespace pulse::platform
