#include "platform/MediaSession.h"

namespace pulse::platform {

MediaSession::MediaSession(QObject* parent) : QObject(parent) {}

MediaSession::~MediaSession() = default;

} // namespace pulse::platform
