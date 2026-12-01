#include "ui/LaunchHandler.h"

#include "playlist/MediaFiles.h"
#include "ui/PlayerController.h"

#include <QList>
#include <QUrl>

namespace pulse::ui {

LaunchHandler::LaunchHandler(PlayerController& player, QObject* parent)
    : QObject(parent), m_player(player) {}

void LaunchHandler::handle(const platform::LaunchRequest& request) {
    const QList<QUrl> urls = playlist::urlsFromArguments(request.arguments, request.directory);
    if (!urls.isEmpty()) {
        if (request.enqueue) {
            m_player.addMedia(urls);
        } else {
            m_player.openMedia(urls);
        }
    }
    if (urls.isEmpty() || !request.enqueue) {
        emit showRequested();
    }
}

} // namespace pulse::ui
