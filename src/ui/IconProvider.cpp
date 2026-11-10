#include "ui/IconProvider.h"

#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QLoggingCategory>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QRegularExpression>
#include <QUrlQuery>

namespace pulse::ui {

namespace {

Q_LOGGING_CATEGORY(lcIcons, "pulse.ui.icons")

constexpr int kDefaultIconSize = 24;
constexpr int kMaxIconSize = 1024;

QMutex g_skinIconsMutex;
QHash<QString, QByteArray> g_skinIcons; // guarded by g_skinIconsMutex

bool isValidIconName(const QString& name) {
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9]+(-[a-z0-9]+)*$"));
    return pattern.match(name).hasMatch();
}

/// Rasterises one SVG document in @p color; a null image if Qt cannot render it.
QImage rasterize(QByteArray svg, const QColor& color, const QSize& size, const QString& name) {
    // SVG has no alpha-less colour syntax for #aarrggbb: paint opaque, apply the alpha afterwards.
    svg.replace("currentColor", QColor(color.rgb()).name(QColor::HexRgb).toLatin1());

    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    reader.setScaledSize(size);
    QImage image = reader.read();
    if (image.isNull()) {
        qCWarning(lcIcons) << "cannot render icon" << name << ":" << reader.errorString();
        return {};
    }
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    if (color.alpha() < 255) {
        QPainter painter(&image);
        painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        painter.fillRect(image.rect(), QColor(0, 0, 0, color.alpha()));
    }
    return image;
}

} // namespace

void setSkinIcons(const QHash<QString, QByteArray>& svgByName) {
    const QMutexLocker lock(&g_skinIconsMutex);
    g_skinIcons = svgByName;
}

QImage renderIcon(const QString& name, const QColor& color, const QSize& size) {
    if (!isValidIconName(name) || !color.isValid() || size.width() <= 0 || size.height() <= 0 ||
        size.width() > kMaxIconSize || size.height() > kMaxIconSize) {
        return {};
    }

    // The skin's icon first; the built-in one if the skin has none of that name or its SVG
    // cannot be drawn.
    QByteArray fromSkin;
    {
        const QMutexLocker lock(&g_skinIconsMutex);
        fromSkin = g_skinIcons.value(name);
    }
    if (!fromSkin.isEmpty()) {
        QImage image = rasterize(fromSkin, color, size, name);
        if (!image.isNull()) {
            return image;
        }
    }

    QFile file(QString::fromLatin1(IconProvider::kResourceDir) + name + QStringLiteral(".svg"));
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcIcons) << "unknown icon" << name;
        return {};
    }
    return rasterize(file.readAll(), color, size, name);
}

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage IconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const qsizetype queryAt = id.indexOf(QLatin1Char('?'));
    const QString name = queryAt < 0 ? id : id.left(queryAt);

    QColor color(Qt::white);
    if (queryAt >= 0) {
        const QString hex = QUrlQuery(id.mid(queryAt + 1)).queryItemValue(QStringLiteral("color"));
        const QColor parsed(QLatin1Char('#') + hex);
        if (parsed.isValid()) {
            color = parsed;
        }
    }

    const QSize wanted = requestedSize.isValid() && !requestedSize.isEmpty()
                             ? requestedSize
                             : QSize(kDefaultIconSize, kDefaultIconSize);
    const QImage image = renderIcon(name, color, wanted);
    if (size != nullptr) {
        *size = image.size();
    }
    return image;
}

} // namespace pulse::ui
