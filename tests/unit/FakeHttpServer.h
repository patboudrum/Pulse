#pragma once

// A web server on this machine for the tests of the online lookup: no test talks to the Internet.
// It answers what a handler says and records every request it gets (so that a test can check what
// was sent, and that nothing was sent when nothing should be).

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

#include <functional>

struct FakeRequest {
    QByteArray method;
    QByteArray target;                     ///< path and query, as sent (percent-encoded)
    QHash<QByteArray, QByteArray> headers; ///< names in lower case
    qint64 atMs = 0;                       ///< when it arrived, from the server's start
    [[nodiscard]] QByteArray header(const QByteArray& name) const {
        return headers.value(name.toLower());
    }
};

struct FakeResponse {
    int status = 200;
    QByteArray body;
    QByteArray contentType = "application/json";
    QHash<QByteArray, QByteArray> headers;
    bool hang = false; ///< never answers (a server that is stuck)
};

class FakeHttpServer : public QObject {
public:
    using Handler = std::function<FakeResponse(const FakeRequest&)>;

    explicit FakeHttpServer(QObject* parent = nullptr) : QObject(parent) {
        m_clock.start();
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = m_server.nextPendingConnection()) {
                socket->setParent(this);
                connect(socket, &QTcpSocket::readyRead, this,
                        [this, socket] { onReadable(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    [[nodiscard]] bool start() { return m_server.listen(QHostAddress::LocalHost, 0); }
    [[nodiscard]] QUrl url() const {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort()));
    }
    void setHandler(Handler handler) { m_handler = std::move(handler); }
    [[nodiscard]] const QList<FakeRequest>& requests() const { return m_requests; }
    [[nodiscard]] int count() const { return static_cast<int>(m_requests.size()); }

private:
    void onReadable(QTcpSocket* socket) {
        m_buffers[socket].append(socket->readAll());
        const QByteArray& data = m_buffers[socket];
        const qsizetype end = data.indexOf("\r\n\r\n");
        if (end < 0) {
            return;
        }
        FakeRequest request;
        request.atMs = m_clock.elapsed();
        const QList<QByteArray> lines = data.left(end).split('\n');
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        request.method = first.value(0);
        request.target = first.value(1);
        for (qsizetype i = 1; i < lines.size(); ++i) {
            const qsizetype colon = lines.at(i).indexOf(':');
            if (colon > 0) {
                request.headers.insert(lines.at(i).left(colon).trimmed().toLower(),
                                       lines.at(i).mid(colon + 1).trimmed());
            }
        }
        m_buffers.remove(socket);
        m_requests.append(request);
        const FakeResponse response =
            m_handler ? m_handler(request) : FakeResponse{404, {}, {}, {}, false};
        if (response.hang) {
            return;
        }
        QByteArray out = "HTTP/1.1 " + QByteArray::number(response.status) + " X\r\n";
        out += "Content-Type: " + response.contentType + "\r\n";
        out += "Content-Length: " + QByteArray::number(response.body.size()) + "\r\n";
        out += "Connection: close\r\n";
        for (auto it = response.headers.cbegin(); it != response.headers.cend(); ++it) {
            out += it.key() + ": " + it.value() + "\r\n";
        }
        out += "\r\n";
        socket->write(out);
        socket->write(response.body);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
    QElapsedTimer m_clock;
    Handler m_handler;
    QList<FakeRequest> m_requests;
    QHash<QTcpSocket*, QByteArray> m_buffers;
};
