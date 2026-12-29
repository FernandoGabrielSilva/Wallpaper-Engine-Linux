#include "WebLocalServer.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QTcpSocket>
#include <QUrl>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <algorithm>
#include <memory>

namespace lwe {

WebLocalServer::WebLocalServer(QObject* parent) : QObject(parent) {
    connect(&m_server, &QTcpServer::newConnection, this, &WebLocalServer::handleConnection);
}

bool WebLocalServer::start(const QString& rootDir) {
    stop();
    m_rootDir = QFileInfo(rootDir).absoluteFilePath();
    return m_server.listen(QHostAddress::LocalHost, 0);
}

QUrl WebLocalServer::baseUrl() const {
    if (!m_server.isListening()) return {};
    QUrl u;
    u.setScheme("http");
    u.setHost("127.0.0.1");
    u.setPort(m_server.serverPort());
    u.setPath("/");
    return u;
}

void WebLocalServer::stop() {
    if (m_server.isListening()) m_server.close();
}

static QByteArray httpResponse(int status, const QByteArray& reason, const QByteArray& contentType,
                               const QByteArray& body, const QList<QPair<QByteArray,QByteArray>>& extra = {}) {
    QByteArray out;
    out += "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
    out += "Content-Type: " + contentType + "\r\n";
    out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    out += "Access-Control-Allow-Origin: *\r\n";
    out += "Accept-Ranges: bytes\r\n";
    out += "Connection: close\r\n";
    for (const auto& h : extra) out += h.first + ": " + h.second + "\r\n";
    out += "\r\n";
    out += body;
    return out;
}

static bool inRoot(const QString& root, const QString& candidate) {
    const QString r = QFileInfo(root).canonicalFilePath();
    const QString c = QFileInfo(candidate).canonicalFilePath();
    if (r.isEmpty() || c.isEmpty()) return false;
    return c == r || c.startsWith(r + QDir::separator());
}

void WebLocalServer::handleConnection() {
    while (QTcpSocket* sock = m_server.nextPendingConnection()) {
        auto buf = std::make_shared<QByteArray>();
        connect(sock, &QTcpSocket::readyRead, this, [this, sock, buf]() {
            buf->append(sock->readAll());
            if (!buf->contains("\r\n\r\n") && !buf->contains("\n\n")) return;
            int status = 0;
            const QByteArray resp = handleRequest(*buf, &status);
            sock->write(resp);
            sock->flush();
            sock->disconnectFromHost();
        });
        connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
    }
}

QByteArray WebLocalServer::handleRequest(const QByteArray& request, int* statusCode) {
    const QList<QByteArray> lines = request.split('\n');
    if (lines.isEmpty()) { if (statusCode) *statusCode=400; return httpResponse(400,"Bad Request","text/plain","bad request"); }
    const QList<QByteArray> parts = lines.first().trimmed().split(' ');
    if (parts.size() < 2) { if (statusCode) *statusCode=400; return httpResponse(400,"Bad Request","text/plain","bad request"); }
    const QByteArray method = parts[0];
    const QUrl url = QUrl::fromEncoded(parts[1]);
    QString path = url.path();
    if (path.isEmpty() || path == "/") path = "/index.html";
    const QString decoded = QUrl::fromPercentEncoding(path.toUtf8());
    const QString candidate = QDir(m_rootDir).absoluteFilePath(decoded.mid(1)); // remove leading /
    const QString canonicalRoot = QFileInfo(m_rootDir).canonicalFilePath();
    const QString canonicalCandidate = QFileInfo(candidate).canonicalFilePath();
    if (canonicalRoot.isEmpty() || canonicalCandidate.isEmpty() || !(canonicalCandidate == canonicalRoot || canonicalCandidate.startsWith(canonicalRoot + QDir::separator()))) {
        if (statusCode) *statusCode=403;
        return httpResponse(403, "Forbidden", "text/plain", "forbidden");
    }

    QFile f(canonicalCandidate);
    if (!f.open(QIODevice::ReadOnly)) {
        if (statusCode) *statusCode=404;
        return httpResponse(404, "Not Found", "text/plain", "not found");
    }
    const QByteArray all = f.readAll();
    const QByteArray contentType = QMimeDatabase().mimeTypeForFile(canonicalCandidate).name().toUtf8();

    // Range
    QByteArray rangeHeader;
    for (const QByteArray& line : lines) {
        if (line.toLower().startsWith("range:")) { rangeHeader = line.mid(6).trimmed(); break; }
    }
    if (!rangeHeader.isEmpty()) {
        QRegularExpression re("bytes=(\\d*)-(\\d*)");
        const auto m = re.match(QString::fromLatin1(rangeHeader));
        if (!m.hasMatch()) { if (statusCode) *statusCode=416; return httpResponse(416,"Range Not Satisfiable","text/plain","bad range", {{"Content-Range","bytes */"+QByteArray::number(all.size())}}); }
        const QString a = m.captured(1);
        const QString b = m.captured(2);
        qint64 start = 0; qint64 end = all.size() - 1;
        if (!a.isEmpty()) start = a.toLongLong();
        if (!b.isEmpty()) end = b.toLongLong();
        if (a.isEmpty() && !b.isEmpty()) { // suffix
            const qint64 len = b.toLongLong();
            start = std::max<qint64>(0, all.size() - len);
            end = all.size() - 1;
        }
        if (start < 0 || end < start || start >= all.size()) {
            if (statusCode) *statusCode=416;
            return httpResponse(416,"Range Not Satisfiable","text/plain","range", {{"Content-Range","bytes */"+QByteArray::number(all.size())}});
        }
        end = std::min<qint64>(end, all.size()-1);
        const QByteArray chunk = all.mid(int(start), int(end-start+1));
        if (statusCode) *statusCode=206;
        return httpResponse(206,"Partial Content",contentType,chunk, {{"Content-Range","bytes "+QByteArray::number(start)+"-"+QByteArray::number(end)+"/"+QByteArray::number(all.size())}});
    }

    if (statusCode) *statusCode=200;
    if (method == "HEAD") return httpResponse(200,"OK",contentType,{});
    return httpResponse(200,"OK",contentType,all);
}

} // namespace lwe
