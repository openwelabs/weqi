// AIManager 异步 QProcess 通信测试：使用本地假适配器，不访问网络。
#include <QtTest/QtTest>
#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>

#include "AIManager.h"
#include "GameController.h"

class TestAIManager : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void asyncMoveReady();
    void cancelDoesNotEmitFailed();
    void timeoutEmitsFailed();
    void realAdapterWithLocalApi();
    void thinkingProgressForwarded();
    void realAdapterStreamingProgress();
    void controllerTriggersConsecutiveAIMoves();
    void requestModelsEmitsList();
    void realAdapterFetchModels();
    void gptSpeedIncludedInMoveRequest();

private:
    QString writeAdapter(const QString &body);
    QTemporaryDir m_dir;
    AIProvider m_provider;
};

void TestAIManager::initTestCase()
{
    QVERIFY(m_dir.isValid());
    m_provider.name = QStringLiteral("Fake");
    m_provider.baseUrl = QStringLiteral("https://example.invalid/v1");
    m_provider.apiKey = QStringLiteral("dummy");
    m_provider.model = QStringLiteral("fake-model");
}

namespace {
// 向上逐级查找真实 ai_adapter/main.py，兼容 Windows 多配置目录（build/tests/Release）
QString findRealAdapter()
{
    const QString base = QCoreApplication::applicationDirPath();
    for (const QString &rel : {QStringLiteral("ai_adapter/main.py"),
                               QStringLiteral("../ai_adapter/main.py"),
                               QStringLiteral("../../ai_adapter/main.py"),
                               QStringLiteral("../../../ai_adapter/main.py"),
                               QStringLiteral("../../../../ai_adapter/main.py")}) {
        const QString candidate = base + QStringLiteral("/") + rel;
        if (QFile::exists(candidate))
            return QDir::cleanPath(candidate);
    }
    return QString();
}
} // namespace

QString TestAIManager::writeAdapter(const QString &body)
{
    const QString path = m_dir.filePath(QStringLiteral("fake_adapter_%1.py")
                                            .arg(QRandomGenerator::global()->generate()));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return QString();
    f.write(body.toUtf8());
    f.close();
    return path;
}

void TestAIManager::asyncMoveReady()
{
    AIManager manager;
    manager.setAdapterPath(writeAdapter(
        "import sys, json\n"
        "json.load(sys.stdin)\n"
        "print(json.dumps({'ok': True, 'move': 'e2e4', 'message': '好棋'}))\n"));
    QSignalSpy spy(&manager, &AIManager::moveReady);
    QSignalSpy failSpy(&manager, &AIManager::failed);

    QVERIFY(manager.requestMove(m_provider, QStringLiteral("fen"), QStringLiteral("white"),
                                QStringList(), QStringList() << QStringLiteral("e2e4")));
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("e2e4"));
    QCOMPARE(spy.at(0).at(1).toString(), QString::fromUtf8("好棋"));
    QCOMPARE(failSpy.count(), 0);
    QVERIFY(!manager.isBusy());
}

void TestAIManager::cancelDoesNotEmitFailed()
{
    AIManager manager;
    manager.setTimeoutMs(3000);
    manager.setAdapterPath(writeAdapter(
        "import sys, json, time\n"
        "json.load(sys.stdin)\n"
        "time.sleep(2)\n"
        "print(json.dumps({'ok': True, 'move': 'e2e4'}))\n"));
    QSignalSpy spy(&manager, &AIManager::moveReady);
    QSignalSpy failSpy(&manager, &AIManager::failed);

    QVERIFY(manager.requestMove(m_provider, QStringLiteral("fen"), QStringLiteral("white"),
                                QStringList(), QStringList()));
    QTRY_VERIFY(manager.isBusy());
    manager.cancel();
    QCOMPARE(manager.isBusy(), false);
    QTest::qWait(300);
    QCOMPARE(spy.count(), 0);
    QCOMPARE(failSpy.count(), 0);
}

void TestAIManager::timeoutEmitsFailed()
{
    AIManager manager;
    manager.setTimeoutMs(300);
    manager.setAdapterPath(writeAdapter(
        "import sys, json, time\n"
        "json.load(sys.stdin)\n"
        "time.sleep(3)\n"
        "print(json.dumps({'ok': True, 'move': 'e2e4'}))\n"));
    QSignalSpy failSpy(&manager, &AIManager::failed);

    QVERIFY(manager.requestMove(m_provider, QStringLiteral("fen"), QStringLiteral("white"),
                                QStringList(), QStringList()));
    QTRY_COMPARE(failSpy.count(), 1);
    QVERIFY(failSpy.at(0).at(0).toString().contains(QStringLiteral("超时")));
    QVERIFY(!manager.isBusy());
}

// 完整链路：C++ AIManager -> 真实 ai_adapter/main.py -> 本地模拟 OpenAI API
void TestAIManager::realAdapterWithLocalApi()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const quint16 port = server.serverPort();

    // 复现 deepseek-chat 真实返回（含 thinking 字段，非流式单块）
    const QByteArray apiBody =
        "{\"choices\":[{\"message\":{\"content\":"
        "\"{\\\"thinking\\\": \\\"抢占中心，打开后和象的线路。\\\", "
        "\\\"move\\\": \\\"e2e4\\\", \\\"message\\\": \\\"开局就冲中心，别磨磨唧唧的。\\\"}\"}}]}";

        QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
            QTcpSocket *sock = server.nextPendingConnection();
        QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, apiBody]() {
            const QByteArray data = sock->readAll();
            if (!data.contains("\r\n\r\n"))
                return;
            const QByteArray head = data.left(data.indexOf("\r\n\r\n"));
            const QByteArray lenLine = "Content-Length: ";
            int idx = head.indexOf(lenLine);
            if (idx < 0)
                return;
            int len = head.mid(idx + lenLine.size()).trimmed().toInt();
            if (data.size() < data.indexOf("\r\n\r\n") + 4 + len)
                return;
            QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                              "Content-Length: " + QByteArray::number(apiBody.size())
                              + "\r\nConnection: close\r\n\r\n" + apiBody;
            sock->write(resp);
            sock->disconnectFromHost();
        });
    });

    AIManager manager;
    manager.setTimeoutMs(10000);
    const QString adapter = findRealAdapter();
    QVERIFY(QFile::exists(adapter));
    manager.setAdapterPath(adapter);

    AIProvider provider = m_provider;
    provider.baseUrl = QStringLiteral("http://127.0.0.1:%1/v1").arg(port);
    QSignalSpy moveSpy(&manager, &AIManager::moveReady);
    QSignalSpy failSpy(&manager, &AIManager::failed);
    QSignalSpy progressSpy(&manager, &AIManager::thinkingProgress);

    QElapsedTimer timer;
    timer.start();
    QVERIFY(manager.requestMove(provider,
                                QStringLiteral("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"),
                                QStringLiteral("white"),
                                QStringList(), QStringList() << QStringLiteral("e2e4"),
                                QString(), QStringLiteral("zh-CN")));
    QTRY_VERIFY_WITH_TIMEOUT(moveSpy.count() > 0 || failSpy.count() > 0, 10000);
    qInfo() << "realAdapter elapsed ms:" << timer.elapsed();
    if (failSpy.count() > 0)
        qWarning() << "realAdapter failed:" << failSpy.at(0).at(0).toString();
    QCOMPARE(failSpy.count(), 0);
    QCOMPARE(moveSpy.at(0).at(0).toString(), QStringLiteral("e2e4"));
    QVERIFY(progressSpy.count() >= 2);
    QCOMPARE(progressSpy.at(0).at(0).toString(), QString::fromUtf8("正在请求 AI 分析局面…"));
    QCOMPARE(progressSpy.at(progressSpy.count() - 1).at(0).toString(),
             QString::fromUtf8("抢占中心，打开后和象的线路。"));
    QVERIFY(timer.elapsed() < 5000);
}

// 适配器逐行输出 NDJSON 思考片段，最后一行输出走法结果
void TestAIManager::thinkingProgressForwarded()
{
    AIManager manager;
    manager.setAdapterPath(writeAdapter(
        "import sys, json\n"
        "json.load(sys.stdin)\n"
        "print(json.dumps({'event': 'thinking', 'text': '正在分析局面…'}, ensure_ascii=False), flush=True)\n"
        "print(json.dumps({'event': 'thinking', 'text': '白方中心占优'}, ensure_ascii=False), flush=True)\n"
        "print(json.dumps({'ok': True, 'move': 'e2e4', 'message': '好棋'}, ensure_ascii=False), flush=True)\n"));
    QSignalSpy progressSpy(&manager, &AIManager::thinkingProgress);
    QSignalSpy moveSpy(&manager, &AIManager::moveReady);

    QVERIFY(manager.requestMove(m_provider, QStringLiteral("fen"), QStringLiteral("white"),
                                QStringList(), QStringList() << QStringLiteral("e2e4")));
    QTRY_COMPARE(moveSpy.count(), 1);
    QCOMPARE(moveSpy.at(0).at(0).toString(), QStringLiteral("e2e4"));
    QCOMPARE(progressSpy.count(), 2);
    QCOMPARE(progressSpy.at(0).at(0).toString(), QString::fromUtf8("正在分析局面…"));
    QCOMPARE(progressSpy.at(1).at(0).toString(), QString::fromUtf8("白方中心占优"));
}

// 完整链路流式：真实 main.py 通过 SSE 边收边输出 NDJSON，C++ 实时转发
void TestAIManager::realAdapterStreamingProgress()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const quint16 port = server.serverPort();

    const QList<QByteArray> chunks = {
        "让我看看局面…",
        "白方中心占优，",
        "我决定走 ",
        "{\"move\": \"e2e4\", \"message\": \"好棋\"}"
    };
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
        QTcpSocket *sock = server.nextPendingConnection();
        QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, chunks]() {
            const QByteArray data = sock->readAll();
            const int sep = data.indexOf("\r\n\r\n");
            if (sep < 0)
                return;
            const QByteArray head = data.left(sep);
            const QByteArray lenLine = "Content-Length: ";
            const int idx = head.indexOf(lenLine);
            if (idx < 0)
                return;
            const int len = head.mid(idx + lenLine.size()).trimmed().toInt();
            if (data.size() < sep + 4 + len)
                return;
            QByteArray sse;
            for (const QByteArray &text : chunks) {
                QJsonObject obj;
                obj["choices"] = QJsonArray{
                    QJsonObject{{"delta", QJsonObject{{"content", QString::fromUtf8(text)}}}}
                };
                sse += "data: " + QJsonDocument(obj).toJson(QJsonDocument::Compact) + "\n\n";
            }
            sse += "data: [DONE]\n\n";
            sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                        "Content-Length: " + QByteArray::number(sse.size())
                        + "\r\nConnection: close\r\n\r\n" + sse);
            sock->disconnectFromHost();
        });
    });

    const QString adapter = findRealAdapter();
    AIManager manager;
    manager.setTimeoutMs(10000);
    manager.setAdapterPath(adapter);
    AIProvider provider = m_provider;
    provider.baseUrl = QStringLiteral("http://127.0.0.1:%1/v1").arg(port);

    QSignalSpy progressSpy(&manager, &AIManager::thinkingProgress);
    QSignalSpy moveSpy(&manager, &AIManager::moveReady);
    QSignalSpy failSpy(&manager, &AIManager::failed);

    QVERIFY(manager.requestMove(provider,
                                QStringLiteral("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"),
                                QStringLiteral("white"), QStringList(),
                                QStringList() << QStringLiteral("e2e4"),
                                QString(), QStringLiteral("zh-CN")));
    QTRY_VERIFY_WITH_TIMEOUT(moveSpy.count() > 0 || failSpy.count() > 0, 10000);
    if (failSpy.count() > 0)
        qWarning() << "streaming failed:" << failSpy.at(0).at(0).toString();
    QCOMPARE(failSpy.count(), 0);
    QCOMPARE(moveSpy.at(0).at(0).toString(), QStringLiteral("e2e4"));
    QVERIFY(progressSpy.count() >= 2);
    QCOMPARE(progressSpy.at(0).at(0).toString(), QString::fromUtf8("正在请求 AI 分析局面…"));
}

// 回归：applyMove 之后必须继续触发 AI，不能只走开局第一步
void TestAIManager::controllerTriggersConsecutiveAIMoves()
{
    AIManager manager;
    manager.setAdapterPath(writeAdapter(
        "import sys, json\n"
        "req = json.load(sys.stdin)\n"
        "move = req['game']['legal_moves'][0]\n"
        "print(json.dumps({'ok': True, 'move': move, 'message': ''}), flush=True)\n"));

    GameController controller;
    controller.setAIManager(&manager);
    controller.setAIGame(true, false, m_provider, AIProvider()); // AI 执白，玩家执黑

    controller.newGame();
    QTRY_VERIFY_WITH_TIMEOUT(controller.history().count() == 1, 8000); // AI 首步

    QVERIFY(controller.tryMove(1, 4, 3, 4)); // 玩家 e7-e5
    QTRY_VERIFY_WITH_TIMEOUT(controller.history().count() == 3, 8000); // AI 第二步
    QVERIFY(!controller.isAIThinking());
}

void TestAIManager::requestModelsEmitsList()
{
    AIManager manager;
    manager.setAdapterPath(writeAdapter(
        "import sys, json\n"
        "req = json.load(sys.stdin)\n"
        "assert req['action'] == 'list_models'\n"
        "print(json.dumps({'ok': True, 'models': ['deepseek-chat', 'deepseek-reasoner']}), flush=True)\n"));
    QSignalSpy modelsSpy(&manager, &AIManager::modelsReady);
    QSignalSpy failSpy(&manager, &AIManager::failed);

    QVERIFY(manager.requestModels(m_provider, 8000));
    QTRY_VERIFY_WITH_TIMEOUT(modelsSpy.count() > 0 || failSpy.count() > 0, 8000);
    QCOMPARE(failSpy.count(), 0);
    QCOMPARE(modelsSpy.count(), 1);
    const QStringList models = modelsSpy.at(0).at(0).toStringList();
    QCOMPARE(models.size(), 2);
    QCOMPARE(models.at(0), QStringLiteral("deepseek-chat"));
}

// 完整链路：真实 main.py 通过 /models 拉取模型列表
void TestAIManager::realAdapterFetchModels()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const quint16 port = server.serverPort();
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
        QTcpSocket *sock = server.nextPendingConnection();
        QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock]() {
            const QByteArray data = sock->readAll();
            const int sep = data.indexOf("\r\n\r\n");
            if (sep < 0)
                return;
            const QByteArray body = "{\"data\":[{\"id\":\"model-a\"},{\"id\":\"model-b\"}]}";
            sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                        "Content-Length: " + QByteArray::number(body.size())
                        + "\r\nConnection: close\r\n\r\n" + body);
            sock->disconnectFromHost();
        });
    });

    const QString adapter = findRealAdapter();
    AIManager manager;
    manager.setTimeoutMs(10000);
    manager.setAdapterPath(adapter);
    AIProvider provider = m_provider;
    provider.baseUrl = QStringLiteral("http://127.0.0.1:%1/v1").arg(port);

    QSignalSpy modelsSpy(&manager, &AIManager::modelsReady);
    QSignalSpy failSpy(&manager, &AIManager::failed);
    QVERIFY(manager.requestModels(provider, 8000));
    QTRY_VERIFY_WITH_TIMEOUT(modelsSpy.count() > 0 || failSpy.count() > 0, 8000);
    if (failSpy.count() > 0)
        qWarning() << "fetch models failed:" << failSpy.at(0).at(0).toString();
    QCOMPARE(failSpy.count(), 0);
    QCOMPARE(modelsSpy.count(), 1);
    QCOMPARE(modelsSpy.at(0).at(0).toStringList(),
             (QStringList() << QStringLiteral("model-a") << QStringLiteral("model-b")));
}

void TestAIManager::gptSpeedIncludedInMoveRequest()
{
    AIManager manager;
    manager.setAdapterPath(writeAdapter(
        "import sys, json\n"
        "req = json.load(sys.stdin)\n"
        "print(json.dumps({'ok': False, 'error': str(req['game'].get('gpt_speed', ''))}), flush=True)\n"));
    QSignalSpy failSpy(&manager, &AIManager::failed);
    QVERIFY(manager.requestMove(m_provider,
                                QStringLiteral("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"),
                                QStringLiteral("white"), {}, {QStringLiteral("e2e4")},
                                QString(), QStringLiteral("en"), QStringLiteral("fast")));
    QTRY_VERIFY_WITH_TIMEOUT(failSpy.count() > 0, 8000);
    QCOMPARE(failSpy.at(0).at(0).toString(), QStringLiteral("fast"));
}

QTEST_MAIN(TestAIManager)
#include "test_ai_manager.moc"
