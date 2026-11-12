#include "ui/CoverImageProvider.h"

#include "cover/CoverStore.h"

#include <QImage>
#include <QPointer>
#include <QRunnable>

#include <atomic>
#include <memory>

namespace pulse::ui {

namespace {

constexpr auto kUrlPrefix = "image://pulse-cover/";
constexpr QByteArray::Base64Options kIdEncoding =
    QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;

/// One cover to find: runs on the pool, answers with `done`.
class CoverJob : public QObject, public QRunnable {
    Q_OBJECT

public:
    CoverJob(cover::CoverStore& store, QString path, QSize requested,
             std::shared_ptr<std::atomic_bool> cancelled)
        : m_store(store), m_path(std::move(path)), m_requested(requested),
          m_cancelled(std::move(cancelled)) {}

    void run() override {
        QImage image;
        QString error;
        if (m_cancelled->load()) {
            error = QStringLiteral("cancelled");
        } else {
            image = m_store.thumbnail(m_path);
            if (image.isNull()) {
                image = CoverImageProvider::emptyImage();
            } else if (m_requested.width() > 0 && m_requested.height() > 0 &&
                       (image.width() > m_requested.width() ||
                        image.height() > m_requested.height())) {
                image = image.scaled(m_requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            m_store.flushIfDue();
        }
        emit done(image, error);
    }

signals:
    void done(const QImage& image, const QString& error);

private:
    cover::CoverStore& m_store;
    QString m_path;
    QSize m_requested;
    std::shared_ptr<std::atomic_bool> m_cancelled;
};

class CoverResponse : public QQuickImageResponse {
    Q_OBJECT

public:
    CoverResponse(cover::CoverStore& store, QThreadPool& pool, const QString& path,
                  const QSize& requested)
        : m_cancelled(std::make_shared<std::atomic_bool>(false)) {
        // The pool deletes the job once it has run. If the response is gone by then (the view
        // stopped asking), the queued connection died with it and the answer is dropped.
        auto* job = new CoverJob(store, path, requested, m_cancelled);
        connect(job, &CoverJob::done, this, &CoverResponse::handleDone, Qt::QueuedConnection);
        pool.start(job);
    }

    [[nodiscard]] QQuickTextureFactory* textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }
    [[nodiscard]] QString errorString() const override { return m_error; }
    void cancel() override { m_cancelled->store(true); }

private slots:
    void handleDone(const QImage& image, const QString& error) {
        m_image = image;
        m_error = error;
        emit finished();
    }

private:
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QImage m_image;
    QString m_error;
};

} // namespace

CoverImageProvider::CoverImageProvider(cover::CoverStore& store) : m_store(store) {
    m_pool.setMaxThreadCount(2);
}

CoverImageProvider::~CoverImageProvider() {
    m_pool.waitForDone(); // the jobs use the store
}

QQuickImageResponse* CoverImageProvider::requestImageResponse(const QString& id,
                                                              const QSize& requestedSize) {
    return new CoverResponse(m_store, m_pool, pathFromId(id), requestedSize);
}

QImage CoverImageProvider::emptyImage() {
    QImage image(1, 1, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

QString CoverImageProvider::urlFor(const QString& audioPath) {
    if (audioPath.isEmpty()) {
        return {};
    }
    return QString::fromLatin1(kUrlPrefix) +
           QString::fromLatin1(audioPath.toUtf8().toBase64(kIdEncoding));
}

QString CoverImageProvider::pathFromId(const QString& id) {
    const QByteArray raw = id.toLatin1();
    // Strict: by default Qt skips what is not base64 and decodes the rest.
    const auto decoded =
        QByteArray::fromBase64Encoding(raw, kIdEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded) {
        return {};
    }
    return QString::fromUtf8(*decoded);
}

QString Covers::url(const QString& audioPath) const {
    return CoverImageProvider::urlFor(audioPath);
}

} // namespace pulse::ui

#include "CoverImageProvider.moc"
