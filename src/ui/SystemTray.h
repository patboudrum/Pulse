#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

#include <QtQml/qqmlregistration.h>

namespace pulse::platform {
class StatusNotifierItem;
}

namespace pulse::ui {

/// The notification-area icon, for QML: an icon, a tooltip and a menu, and what the user does with
/// them. On Linux it is a StatusNotifierItem served over Qt D-Bus (`platform::StatusNotifierItem`);
/// elsewhere it does nothing and says it is not `available` (Windows has its own QML backend,
/// `TrayBackendWindows.qml`, behind the same few properties; ADR-0045).
///
///     SystemTray {
///         visible: true
///         tooltip: "Queen — Bohemian Rhapsody"
///         iconSource: "qrc:/qt/qml/Pulse/Ui/icons/app/pulse.png"
///         items: [ { id: "play", text: "Play" },
///                  { separator: true },
///                  { id: "quit", text: "Quit", enabled: true } ]
///         onActivated: …            // click
///         onMiddleClicked: …
///         onItemTriggered: id => …  // a menu entry was picked
///     }
///
/// An item is a map: `id` (string, what `itemTriggered` reports), `text`, `enabled` (default
/// true), `visible` (default true) or `separator: true`.
class SystemTray : public QObject {
    Q_OBJECT
    QML_ELEMENT

    /// The icon is put up (it only appears while the desktop has a notification area).
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(QString tooltip READ tooltip WRITE setTooltip NOTIFY tooltipChanged)
    /// An image file or `qrc:` resource; sent to the panel at the sizes it asks for.
    Q_PROPERTY(QUrl iconSource READ iconSource WRITE setIconSource NOTIFY iconSourceChanged)
    Q_PROPERTY(QVariantList items READ items WRITE setItems NOTIFY itemsChanged)
    /// The desktop has a notification area with a panel to show the icon.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)

public:
    explicit SystemTray(QObject* parent = nullptr);
    ~SystemTray() override;

    [[nodiscard]] bool visible() const;
    void setVisible(bool visible);
    [[nodiscard]] QString tooltip() const;
    void setTooltip(const QString& tooltip);
    [[nodiscard]] QUrl iconSource() const;
    void setIconSource(const QUrl& source);
    [[nodiscard]] QVariantList items() const;
    void setItems(const QVariantList& items);
    [[nodiscard]] bool available() const;

signals:
    void visibleChanged();
    void tooltipChanged();
    void iconSourceChanged();
    void itemsChanged();
    void availableChanged();
    void activated();
    void middleClicked();
    void itemTriggered(const QString& id);

private:
    bool m_visible = false;
    QString m_tooltip;
    QUrl m_iconSource;
    QVariantList m_items;
    QStringList m_ids; ///< item `id`s, by position (entry id = position + 1)
#ifdef PULSE_PLATFORM_STATUSNOTIFIER
    platform::StatusNotifierItem* m_item = nullptr;
#endif
};

} // namespace pulse::ui
