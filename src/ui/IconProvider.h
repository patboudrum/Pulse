#pragma once

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

namespace pulse::ui {

/// Makes the icons of the active skin replace the built-in ones of the same name (`name` → SVG
/// text, already validated by the skin loader). An icon the skin does not name stays the built-in
/// one; an empty map restores them all. Thread-safe: images are rendered on Qt's loader threads.
/// A skin's SVG may use `currentColor` to follow the colour the UI asks for.
void setSkinIcons(const QHash<QString, QByteArray>& svgByName);

/// Renders one of the built-in monochrome SVG icons (Lucide, see `resources/icons/lucide`) in a
/// given colour and size.
///
/// The icons are stroked with `currentColor`; the colour is substituted in the SVG text before it
/// is rasterised, so one file serves every theme colour and the result stays sharp at any
/// device-pixel ratio. @p name is a bare file name without extension (`[a-z0-9-]+`, nothing else
/// is accepted, so a name can never reach outside the icon directory). Returns a null image when
/// the icon does not exist, the name is invalid, or the SVG image plugin is not available.
[[nodiscard]] QImage renderIcon(const QString& name, const QColor& color, const QSize& size);

/// Image provider behind `image://pulse-icons/<name>?color=<rrggbb>` (QML component `Icon`).
/// The colour is hex without the leading `#`; `aarrggbb` is accepted (the alpha channel then
/// applies to the whole glyph); a missing or invalid colour renders white.
class IconProvider : public QQuickImageProvider {
public:
    /// Resource directory holding the SVG files.
    static constexpr auto kResourceDir = ":/qt/qml/Pulse/Ui/icons/lucide/";

    IconProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

} // namespace pulse::ui
