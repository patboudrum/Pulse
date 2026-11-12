#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QString>
#include <QThreadPool>

#include <QtQml/qqmlregistration.h>

namespace pulse::cover {
class CoverStore;
}

namespace pulse::ui {

/// Serves the cover of an audio file to QML: `image://pulse-cover/<id>` where `<id>` is the file's
/// path (UTF-8, base64url, no padding — a path may hold `?`, `#`, `%`…: the id is made of safe
/// characters only). Build the URL with `Covers.url(path)` in QML, or `urlFor` in C++.
///
/// The work (reading the tags, decoding, scaling) runs on a pool of two threads of its own, never
/// on the thread that loads the images, so a slow disk does not hold up the icons: a view asks, and
/// the image arrives. A file without a cover (or a path that is no file, or an id that is not ours)
/// answers with `emptyImage()`: a transparent 1 x 1 picture, which `CoverImage` takes for "no
/// cover". (An error would do the same job, but QML logs a warning for every `Image` that fails: a
/// list of tracks without covers would fill the console.) The image is scaled down to `sourceSize`
/// when the view gives one, never up; a real thumbnail is always larger than 1 pixel.
///
/// The store must outlive the provider (the provider waits for its jobs when it is destroyed).
class CoverImageProvider : public QQuickAsyncImageProvider {
public:
    static constexpr auto kProviderName = "pulse-cover";

    explicit CoverImageProvider(cover::CoverStore& store);
    ~CoverImageProvider() override;

    QQuickImageResponse* requestImageResponse(const QString& id,
                                              const QSize& requestedSize) override;

    /// What the provider answers when there is no cover: 1 x 1, transparent.
    [[nodiscard]] static QImage emptyImage();
    /// `image://pulse-cover/<id>` for @p audioPath; empty for an empty path.
    [[nodiscard]] static QString urlFor(const QString& audioPath);
    /// The path an id stands for; empty if @p id is not one of ours.
    [[nodiscard]] static QString pathFromId(const QString& id);

private:
    cover::CoverStore& m_store;
    QThreadPool m_pool;
};

/// QML singleton `Covers` (module `Pulse.Ui`): the URL of a file's cover. It holds no state: the
/// image itself comes from the provider the application registers on the engine.
class Covers : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Covers(QObject* parent = nullptr) : QObject(parent) {}

    /// The URL to give an `Image` for the cover of @p audioPath ("" when there is no path).
    Q_INVOKABLE [[nodiscard]] QString url(const QString& audioPath) const;
};

} // namespace pulse::ui
