#pragma once

#include <QObject>
#include <QTcpServer>
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QString>

class QTcpSocket;
class MainWindow;
class GameController;

// 本机 DSH 控制桥：仅监听 127.0.0.1，Bearer token 鉴权。
// DSH 插件通过 bridge.json 获取端口/令牌，可启动 Weqi、订阅事件并驱动合法落子。
// 所有落子均经 GameController 合法性校验，桥接端不能直接改写棋盘状态。
class BridgeServer : public QObject
{
    Q_OBJECT

public:
    explicit BridgeServer(MainWindow *window, QObject *parent = nullptr);

    bool start(quint16 port = 31811);
    void stop();
    bool isRunning() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString token() const { return m_token; }
    QString bindingFilePath() const;
    bool isBridgeOwner() const { return m_bridgeOwner; }

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void onMoveCommitted();
    void onGameOver();
    void onUndoPerformed();
    void onGameReset();

private:
    struct Connection {
        QByteArray buffer;
        bool headerDone = false;
        bool sse = false;
    };

    void handleRequest(QTcpSocket *socket, const QString &method,
                       const QString &path, const QByteArray &body,
                       const QHash<QString, QString> &headers);
    void sendJson(QTcpSocket *socket, int status, const QJsonObject &obj);
    void startSse(QTcpSocket *socket);
    void broadcastEvent(const QString &event, const QJsonObject &data);
    QJsonObject statusJson() const;
    static QString resultString(int result);
    static bool constantTimeEquals(const QByteArray &a, const QByteArray &b);

    MainWindow *m_window = nullptr;
    GameController *m_controller = nullptr;
    QTcpServer m_server;
    QHash<QTcpSocket *, Connection> m_connections;
    QString m_token;
    int m_seq = 0;
    bool m_bridgeOwner = false;   // 当前对局是否由 DSH 桥接发起
    bool m_pendingBridgeMove = false;
};
