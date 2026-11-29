#pragma once

#include "online/OnlineLookup.h"
#include "ui/PlayerController.h"

#include <QString>

namespace pulse::ui {

/// What the online services are told about the loaded track: its tags (never the file name: a track
/// without tags is not looked up) and its length. Nothing else about the file or the machine.
inline online::TrackQuery onlineQueryOf(const PlayerController& player) {
    const metadata::TrackMetadata& tags = player.metadata();
    online::TrackQuery query;
    query.title = QString::fromStdString(tags.title);
    query.artist = QString::fromStdString(tags.artist);
    query.album = QString::fromStdString(tags.album);
    query.albumArtist = QString::fromStdString(tags.albumArtist);
    query.durationSec = player.duration();
    return query;
}

} // namespace pulse::ui
