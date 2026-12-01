#pragma once

#include <QObject>
#include <QString>

namespace pulse::platform {

/// A desktop notification over the freedesktop standard (`org.freedesktop.Notifications`: KDE
/// Plasma, GNOME, Xfce, dunst…), through Qt D-Bus alone.
///
/// Each call replaces the notification the previous one made, so a run of tracks does not pile up
/// a column of them. The picture is a file on this machine (`image-path`). The body is sent as
/// markup only if the server says it understands it (`body-markup` among its capabilities), with
/// `&`, `<` and `>` escaped; otherwise as plain text. Everything is asynchronous and every failure
/// is swallowed: without a session bus or a notification server nothing is shown and the program
/// goes on.
///
/// Used from the GUI thread.
class DesktopNotifier : public QObject {
    Q_OBJECT

public:
    /// @p desktopEntry names the application's `.desktop` file (without the extension): the
    /// server groups the notification under it and takes its icon. @p service overrides the bus
    /// name (for the tests).
    explicit DesktopNotifier(QString applicationName, QString desktopEntry, QString service = {},
                             QObject* parent = nullptr);
    ~DesktopNotifier() override;

    /// Shows (or updates) the notification. @p imageFile may be empty.
    void notify(const QString& title, const QString& body, const QString& imageFile);

    /// The notification server could not be reached the last time (or never was asked).
    [[nodiscard]] bool failed() const { return m_failed; }

private:
    struct Pending {
        QString title;
        QString body;
        QString image;
    };

    void askCapabilities();
    void send(const Pending& what);

    QString m_applicationName;
    QString m_desktopEntry;
    QString m_service;
    unsigned m_lastId = 0; ///< what the server called our last notification (0: none yet)
    bool m_markup = false; ///< the server understands markup in the body
    bool m_known = false;  ///< the capabilities were read
    bool m_asking = false; ///< they are being read
    bool m_failed = false;
    bool m_hasPending = false;
    Pending m_pending; ///< the latest request, while the capabilities are being read
};

} // namespace pulse::platform
