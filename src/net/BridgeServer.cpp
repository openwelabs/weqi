#include "BridgeServer.h"

#include <QTcpSocket>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <QFile>
#include <QCoreApplication>

#include "MainWindow.h"
#include "GameController.h"
#include "DataPaths.h"
#include "AIProviderManager.h"

namespace {

constexpr int kMaxHeaderBytes = 8192;
constexpr int kMaxBodyBytes = 65536;

QString reasonPhrase(int status)
{
    switch (status) {
    case 200: return QStringLiteral("OK");
    case 400: return QStringLiteral("Bad Request");
    case 401: return QStringLiteral("Unauthorized");
    case 404: return QStringLiteral("Not Found");
    case 405: return QStringLiteral("Method Not Allowed");
    case 413: return QStringLiteral("Payload Too Large");
    default:  return QStringLiteral("Internal Server Error");
    }
}

} // namespace

BridgeServer::BridgeServer(MainWindow *window, QObject *parent)
    : QObject(parent)
    , m_window(window)
    , m_controller(window ? window->controller() : nullptr)
{
    connect(&m_server, &QTcpServer::newConnection, this, &BridgeServer::onNewConnection);
    if (m_controller) {
        connect(m_controller, &GameController::moveCommitted, this, &BridgeServer::onMoveCommitted);
        connect(m_controller, QOverload<GameController::Result, const QString &>::of(&GameController::gameOver),
                this, &BridgeServer::onGameOver);
        connect(m_controller, &GameController::undoPerformed, this, &BridgeServer::onUndoPerformed);
        connect(m_controller, &GameController::gameReset, this, &BridgeServer::onGameReset);
    }
}

QString BridgeServer::bindingFilePath() const
{
    return DataPaths::bridgeFile();
}

bool BridgeServer::constantTimeEquals(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a.at(i)) ^ static_cast<unsigned char>(b.at(i));
    return diff == 0;
}

bool BridgeServer::start(quint16 port)
{
    if (m_server.isListening())
        return true;
    if (m_token.isEmpty())
        m_token = QUuid::createUuid().toString(QUuid::WithoutBraces)
                  + QUuid::createUuid().toString(QUuid::WithoutBraces);

    if (!m_server.listen(QHostAddress::LocalHost, port)) {
        // 指定端口被占用时退回临时端口，凭据文件会写入真实端口
        if (port == 0 || !m_server.listen(QHostAddress::LocalHost, 0))
            return false;
    }

    QJsonObject obj;
    obj[QStringLiteral("port")] = static_cast<int>(m_server.serverPort());
    obj[QStringLiteral("token")] = m_token;
    obj[QStringLiteral("pid")] = static_cast<int>(QCoreApplication::applicationPid());
    obj[QStringLiteral("executable")] = QCoreApplication::applicationFilePath();
    obj[QStringLiteral("protocol")] = QStringLiteral("weqi-bridge/v1");
    DataPaths::writeJsonAtomic(bindingFilePath(), QJsonDocument(obj), true);
    return true;
}

void BridgeServer::stop()
{
    for (QTcpSocket *socket : m_connections.keys())
        socket->disconnectFromHost();
    m_connections.clear();
    m_server.close();
    QFile::remove(bindingFilePath());
}

void BridgeServer::onNewConnection()
{
    while (m_server.hasPendingConnections()) {
        QTcpSocket *socket = m_server.nextPendingConnection();
        if (!socket)
            continue;
        // 仅允许回环地址接入
        if (socket->peerAddress() != QHostAddress::LocalHost
            && socket->peerAddress() != QHostAddress::LocalHostIPv6) {
            socket->disconnectFromHost();
            continue;
        }
        m_connections.insert(socket, Connection());
        connect(socket, &QTcpSocket::readyRead, this, &BridgeServer::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &BridgeServer::onDisconnected);
    }
}

void BridgeServer::onDisconnected()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket)
        return;
    m_connections.remove(socket);
    socket->deleteLater();
}

void BridgeServer::onReadyRead()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket || !m_connections.contains(socket))
        return;
    Connection &conn = m_connections[socket];
    conn.buffer += socket->readAll();
    if (conn.buffer.size() > kMaxHeaderBytes + kMaxBodyBytes) {
        sendJson(socket, 413, QJsonObject{{QStringLiteral("ok"), false},
                                          {QStringLiteral("error"), QStringLiteral("payload_too_large")}});
        socket->disconnectFromHost();
        return;
    }

    const int headerEnd = conn.buffer.indexOf("\r\n\r\n");
    if (headerEnd < 0)
        return;

    QHash<QString, QString> headers;
    const QByteArray headerBlock = conn.buffer.left(headerEnd);
    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        socket->disconnectFromHost();
        return;
    }
    const QList<QByteArray> requestParts = lines.at(0).trimmed().split(' ');
    if (requestParts.size() < 3) {
        socket->disconnectFromHost();
        return;
    }
    const QString method = QString::fromLatin1(requestParts.at(0));
    const QString path = QString::fromLatin1(requestParts.at(1));

    for (int i = 1; i < lines.size(); ++i) {
        const int colon = lines.at(i).indexOf(':');
        if (colon <= 0)
            continue;
        headers.insert(QString::fromLatin1(lines.at(i).left(colon)).trimmed().toLower(),
                       QString::fromLatin1(lines.at(i).mid(colon + 1)).trimmed());
    }

    const int contentLength = headers.value(QStringLiteral("content-length")).toInt();
    if (contentLength < 0 || contentLength > kMaxBodyBytes) {
        sendJson(socket, 413, QJsonObject{{QStringLiteral("ok"), false},
                                          {QStringLiteral("error"), QStringLiteral("payload_too_large")}});
        socket->disconnectFromHost();
        return;
    }
    const int bodyStart = headerEnd + 4;
    if (conn.buffer.size() < bodyStart + contentLength)
        return;

    const QByteArray body = conn.buffer.mid(bodyStart, contentLength);
    conn.buffer.clear();
    conn.headerDone = true;
    handleRequest(socket, method, path, body, headers);
}

void BridgeServer::handleRequest(QTcpSocket *socket, const QString &method,
                                 const QString &path, const QByteArray &body,
                                 const QHash<QString, QString> &headers)
{
    const QByteArray auth = headers.value(QStringLiteral("authorization")).toUtf8();
    if (!constantTimeEquals(auth, "Bearer " + m_token.toUtf8())) {
        sendJson(socket, 401, QJsonObject{{QStringLiteral("ok"), false},
                                          {QStringLiteral("error"), QStringLiteral("unauthorized")}});
        socket->disconnectFromHost();
        return;
    }

    if (path == QStringLiteral("/api/v1/events") && method == QStringLiteral("GET")) {
        startSse(socket);
        return;
    }
    if (path == QStringLiteral("/api/v1/status") && method == QStringLiteral("GET")) {
        sendJson(socket, 200, statusJson());
        socket->disconnectFromHost();
        return;
    }

    QJsonParseError parseError;
    QJsonObject payload = QJsonDocument::fromJson(body, &parseError).object();
    if (!body.isEmpty() && parseError.error != QJsonParseError::NoError) {
        sendJson(socket, 400, QJsonObject{{QStringLiteral("ok"), false},
                                          {QStringLiteral("error"), QStringLiteral("invalid_json")}});
        socket->disconnectFromHost();
        return;
    }

    if (path == QStringLiteral("/api/v1/move") && method == QStringLiteral("POST")) {
        const QString uci = payload.value(QStringLiteral("uci")).toString().trimmed().toLower();
        QString error;
        m_pendingBridgeMove = true;
        const bool ok = m_controller && m_controller->tryMoveUci(uci, &error);
        m_pendingBridgeMove = false;
        if (!ok) {
            sendJson(socket, 400, QJsonObject{{QStringLiteral("ok"), false},
                                              {QStringLiteral("error"), error.isEmpty()
                                                  ? QStringLiteral("illegal_move") : error}});
        } else {
            QJsonObject res = statusJson();
            res[QStringLiteral("ok")] = true;
            sendJson(socket, 200, res);
        }
        socket->disconnectFromHost();
        return;
    }

    if (path == QStringLiteral("/api/v1/new-game") && method == QStringLiteral("POST")) {
        const bool aiEnabled = payload.value(QStringLiteral("aiEnabled")).toBool(false);
        const QString aiSide = payload.value(QStringLiteral("aiSide")).toString().toLower();
        const QString providerId = payload.value(QStringLiteral("providerId")).toString();
        const bool aiIsWhite = aiSide == QStringLiteral("white");
        const bool aiIsBlack = aiSide == QStringLiteral("black");
        const AIProvider *p = providerId.isEmpty() ? nullptr
                                                   : m_window->aiProviders()->providerById(providerId);
        if (!p && m_window->aiProviders()->count() > 0)
            p = m_window->aiProviders()->provider(0);

        m_bridgeOwner = true;
        if (aiEnabled && p && (aiIsWhite || aiIsBlack)) {
            const QString aiName = p->name;
            m_window->startAIGame(GameMode::HumanVsAI, QStringLiteral("AI"),
                                  aiIsWhite ? aiName : QStringLiteral("DSH"),
                                  aiIsBlack ? aiName : QStringLiteral("DSH"),
                                  aiIsWhite, aiIsBlack, p->id, p->id);
        } else {
            m_window->startGame(GameMode::HumanVsHuman, QStringLiteral("DSH"),
                                QStringLiteral("DSH"), QStringLiteral("DSH"));
        }
        QJsonObject res = statusJson();
        res[QStringLiteral("ok")] = true;
        sendJson(socket, 200, res);
        socket->disconnectFromHost();
        return;
    }

    if (path == QStringLiteral("/api/v1/undo") && method == QStringLiteral("POST")) {
        const bool ok = m_controller && m_controller->undo();
        QJsonObject res = statusJson();
        res[QStringLiteral("ok")] = ok;
        sendJson(socket, ok ? 200 : 400, res);
        socket->disconnectFromHost();
        return;
    }

    if (path == QStringLiteral("/api/v1/chat") && method == QStringLiteral("POST")) {
        const QString msg = payload.value(QStringLiteral("message")).toString();
        if (m_controller)
            m_controller->emitBridgeMessage(msg);
        sendJson(socket, 200, QJsonObject{{QStringLiteral("ok"), true}});
        socket->disconnectFromHost();
        return;
    }

    sendJson(socket, path.startsWith(QStringLiteral("/api/v1/")) ? 404 : 404,
             QJsonObject{{QStringLiteral("ok"), false},
                         {QStringLiteral("error"), QStringLiteral("not_found")}});
    socket->disconnectFromHost();
}

void BridgeServer::sendJson(QTcpSocket *socket, int status, const QJsonObject &obj)
{
    const QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    QByteArray response;
    response += "HTTP/1.1 " + QByteArray::number(status) + " " + reasonPhrase(status).toUtf8() + "\r\n";
    response += "Content-Type: application/json; charset=utf-8\r\n";
    response += "Content-Length: " + QByteArray::number(data.size()) + "\r\n";
    response += "Cache-Control: no-store\r\n";
    response += "Connection: close\r\n\r\n";
    response += data;
    socket->write(response);
    socket->flush();
}

void BridgeServer::startSse(QTcpSocket *socket)
{
    if (!m_connections.contains(socket))
        return;
    m_connections[socket].sse = true;
    QByteArray response;
    response += "HTTP/1.1 200 OK\r\n";
    response += "Content-Type: text/event-stream; charset=utf-8\r\n";
    response += "Cache-Control: no-cache\r\n";
    response += "Connection: keep-alive\r\n\r\n";
    response += "event: status\ndata: " + QJsonDocument(statusJson()).toJson(QJsonDocument::Compact) + "\n\n";
    socket->write(response);
    socket->flush();
}

void BridgeServer::broadcastEvent(const QString &event, const QJsonObject &data)
{
    QJsonObject frame = data;
    frame[QStringLiteral("event")] = event;
    frame[QStringLiteral("seq")] = ++m_seq;
    const QByteArray line = "event: " + event.toUtf8() + "\ndata: "
                            + QJsonDocument(frame).toJson(QJsonDocument::Compact) + "\n\n";
    for (auto it = m_connections.constBegin(); it != m_connections.constEnd(); ++it) {
        if (it.value().sse) {
            it.key()->write(line);
            it.key()->flush();
        }
    }
}

QString BridgeServer::resultString(int result)
{
    switch (static_cast<GameController::Result>(result)) {
    case GameController::Result::WhiteWin: return QStringLiteral("white_win");
    case GameController::Result::BlackWin: return QStringLiteral("black_win");
    case GameController::Result::Draw:     return QStringLiteral("draw");
    default:                               return QStringLiteral("ongoing");
    }
}

QJsonObject BridgeServer::statusJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("ok")] = true;
    obj[QStringLiteral("protocol")] = QStringLiteral("weqi-bridge/v1");
    if (!m_controller) {
        obj[QStringLiteral("error")] = QStringLiteral("no_controller");
        return obj;
    }
    const PieceColor turn = m_controller->currentTurn();
    obj[QStringLiteral("fen")] = m_controller->state().toFen();
    obj[QStringLiteral("turn")] = turn == PieceColor::White ? QStringLiteral("white") : QStringLiteral("black");
    obj[QStringLiteral("legalMoves")] = QJsonArray::fromStringList(m_controller->legalUciMoves());
    obj[QStringLiteral("lastMoveUci")] = m_controller->lastMoveUci();
    obj[QStringLiteral("result")] = resultString(static_cast<int>(m_controller->result()));
    obj[QStringLiteral("resultReason")] = m_controller->resultReason();
    obj[QStringLiteral("aiEnabled")] = m_controller->isWhiteAI() || m_controller->isBlackAI();
    obj[QStringLiteral("aiSide")] = m_controller->isWhiteAI() ? QStringLiteral("white")
                                  : (m_controller->isBlackAI() ? QStringLiteral("black") : QString());
    obj[QStringLiteral("bridgeOwner")] = m_bridgeOwner;
    QJsonArray history;
    for (int i = 0; i < m_controller->history().count(); ++i)
        history.append(m_controller->history().at(i).san);
    obj[QStringLiteral("moveHistory")] = history;
    return obj;
}

void BridgeServer::onMoveCommitted()
{
    if (!m_controller)
        return;
    QString actor = QStringLiteral("human");
    const QString lastUci = m_controller->lastMoveUci();
    if (m_pendingBridgeMove) {
        actor = QStringLiteral("bridge");
    } else {
        // 走子后轮到对方，因此刚刚落子方是当前回合的反方
        const PieceColor mover = m_controller->currentTurn() == PieceColor::White
                                     ? PieceColor::Black : PieceColor::White;
        if ((mover == PieceColor::White && m_controller->isWhiteAI())
            || (mover == PieceColor::Black && m_controller->isBlackAI()))
            actor = QStringLiteral("ai");
    }
    QJsonObject ev = statusJson();
    ev.remove(QStringLiteral("ok"));
    ev.remove(QStringLiteral("protocol"));
    ev[QStringLiteral("uci")] = lastUci;
    ev[QStringLiteral("actor")] = actor;
    broadcastEvent(QStringLiteral("move"), ev);
}

void BridgeServer::onGameOver()
{
    if (!m_controller)
        return;
    broadcastEvent(QStringLiteral("game_over"),
                   QJsonObject{{QStringLiteral("result"), resultString(static_cast<int>(m_controller->result()))},
                               {QStringLiteral("reason"), m_controller->resultReason()}});
}

void BridgeServer::onUndoPerformed()
{
    broadcastEvent(QStringLiteral("undo"), statusJson());
}

void BridgeServer::onGameReset()
{
    broadcastEvent(QStringLiteral("reset"), statusJson());
}
