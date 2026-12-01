#pragma once

#include "platform/SingleInstance.h"

#include <QObject>

namespace pulse::ui {

class PlayerController;

/// What a launch of the program means for the running player: this launch's own command line, and
/// the command line of a later launch that was handed over (`platform::SingleInstance`).
///
///  - files, folders and playlists named: they **replace** the list and start playing, or with
///    `--enqueue` are **added** to it (playing begins if the player was idle);
///  - nothing usable named (a bare second launch, only addresses the player cannot open): nothing
///    changes in the list;
///  - the window is asked to come to the front (`showRequested`) — except for an `--enqueue` with
///    files, which is a background action (a file manager's "Add to PULSE") and must not steal the
///    focus.
///
/// It has no QML face. Created by the application; the player must outlive it.
class LaunchHandler : public QObject {
    Q_OBJECT

public:
    explicit LaunchHandler(PlayerController& player, QObject* parent = nullptr);

public slots:
    void handle(const pulse::platform::LaunchRequest& request);

signals:
    /// The window should be shown and raised.
    void showRequested();

private:
    PlayerController& m_player;
};

} // namespace pulse::ui
