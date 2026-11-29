#pragma once

#include <QImage>
#include <QList>
#include <QObject>
#include <QString>

class QDBusServiceWatcher;

namespace pulse::platform {

class StatusNotifierItemAdaptor;
class StatusNotifierMenuAdaptor;

/// One entry of the icon's context menu.
struct TrayMenuEntry {
    int id = 0;    ///< what `menuItemTriggered` reports (the host never sees anything else)
    QString label; ///< plain text: no mnemonic marker, "_" and "&" are shown as written
    bool enabled = true;
    bool visible = true;
    bool separator = false;
};

/// The notification-area icon of a Linux desktop: a StatusNotifierItem (the freedesktop /
/// KDE protocol that KDE Plasma, GNOME with the AppIndicator extension, Xfce, Cinnamon, … show),
/// with its menu served over `com.canonical.dbusmenu`, over Qt D-Bus alone.
///
/// Why not Qt's own tray icon: `QSystemTrayIcon` needs Qt Widgets, Qt Labs Platform's
/// `SystemTrayIcon` is made by the *platform theme*, and the one PULSE needs (the desktop portal's,
/// for the real file dialogs) makes none, while the KDE one needs a `QApplication` (ADR-0045).
///
/// The icon lives only while `shown()`: it is registered with the desktop's
/// `org.kde.StatusNotifierWatcher` as soon as there is one *with a panel to show it*
/// (`available()`), again each time the watcher comes back (the panel restarted), and withdrawn
/// when hidden. Everything is asynchronous: a panel that is slow or absent never blocks the
/// program. Used from the GUI thread only.
class StatusNotifierItem : public QObject {
    Q_OBJECT

public:
    /// @p id is the short, stable name the panel knows the icon by (its settings key).
    explicit StatusNotifierItem(QString id, QObject* parent = nullptr);
    ~StatusNotifierItem() override;

    /// A watcher with a host (a panel) is on the bus: an icon would be seen.
    [[nodiscard]] bool available() const;
    [[nodiscard]] bool shown() const;
    /// Puts the icon up (registers it) or takes it down. Harmless without a panel: it is put up
    /// when one appears.
    void setShown(bool shown);

    void setTitle(const QString& title);
    /// What the panel shows when the pointer rests on the icon: a bold line and a plain one.
    void setToolTip(const QString& title, const QString& description = {});
    /// Any size: it is sent at the sizes panels ask for (16 to 64 px).
    void setIcon(const QImage& icon);
    /// The context menu, in order. Changes are announced to the panel.
    void setMenu(const QList<TrayMenuEntry>& entries);

    /// The bus name the item is served under (for the tests).
    [[nodiscard]] QString serviceName() const;

signals:
    void availableChanged();
    /// Primary click.
    void activated();
    /// Middle click.
    void secondaryActivated();
    /// The user picked an entry of the menu.
    void menuItemTriggered(int id);
    /// The panel is about to open the menu (a last chance to update it).
    void menuAboutToShow();

private slots:
    /// Asks the bus whether a watcher is there, then (async) whether it has a host.
    void refreshWatcher();

private:
    friend class StatusNotifierItemAdaptor;
    friend class StatusNotifierMenuAdaptor;

    void exportObjects();
    void withdraw();
    void setAvailable(bool available);
    void registerWithWatcher();

    QString m_id;
    QString m_service;
    QString m_title;
    QString m_toolTipTitle;
    QString m_toolTipText;
    QImage m_icon;
    QList<TrayMenuEntry> m_menu;
    unsigned m_menuRevision = 1;
    bool m_shown = false;
    bool m_exported = false;
    bool m_watcherPresent = false;
    bool m_hostPresent = false;
    bool m_available = false;
    bool m_registered = false; ///< told to the current watcher
    QDBusServiceWatcher* m_watcher = nullptr;
    QObject* m_itemObject = nullptr;
    QObject* m_menuObject = nullptr;
    StatusNotifierItemAdaptor* m_itemAdaptor = nullptr;
    StatusNotifierMenuAdaptor* m_menuAdaptor = nullptr;
    unsigned m_refreshGeneration = 0;
};

} // namespace pulse::platform
