// UI 回归测试：验证 AI 思考面板与实时思考内容确实可见。
#include <QApplication>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QLabel>
#include <QFrame>
#include <QComboBox>
#include <QLineEdit>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include "MainWindow.h"
#include "GamePage.h"
#include "GameController.h"
#include "SettingsPage.h"
#include "BridgeServer.h"

class TestUiThinking : public QObject
{
    Q_OBJECT

private slots:
    void thinkingPanelShownAndProgressDisplayed();
    void providerPresetAutofillsForm();
    void bridgeServerEndToEnd();
};

void TestUiThinking::thinkingPanelShownAndProgressDisplayed()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());

    MainWindow window;
    window.show();
    window.showGame(); // 切到对局页，否则页面未显示时子控件 isVisible() 恒为 false
    GamePage *page = window.findChild<GamePage *>();
    QVERIFY(page != nullptr);
    GameController *controller = window.controller();
    QVERIFY(controller != nullptr);

    QVERIFY(QMetaObject::invokeMethod(controller, "aiThinkingChanged",
                                      Q_ARG(bool, true),
                                      Q_ARG(QString, QStringLiteral("AI")),
                                      Q_ARG(QString, QStringLiteral("model"))));
    QVERIFY(QMetaObject::invokeMethod(controller, "aiThinkingProgress",
                                      Q_ARG(QString, QString::fromUtf8("抢占中心，打开后和象的线路。"))));

    QTextEdit *detail = page->findChild<QTextEdit *>();
    QVERIFY(detail != nullptr);
    QCOMPARE(detail->toPlainText(), QString::fromUtf8("抢占中心，打开后和象的线路。"));
    QVERIFY(detail->isVisible());
    QVERIFY(detail->parentWidget() != nullptr && detail->parentWidget()->isVisible());

    // 落子后保留思考内容，面板仍可见
    QVERIFY(QMetaObject::invokeMethod(controller, "aiThinkingChanged",
                                      Q_ARG(bool, false),
                                      Q_ARG(QString, QString()),
                                      Q_ARG(QString, QString())));
    QVERIFY(detail->isVisible());
    QCOMPARE(detail->toPlainText(), QString::fromUtf8("抢占中心，打开后和象的线路。"));
}

void TestUiThinking::providerPresetAutofillsForm()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());

    MainWindow window;
    window.show();
    window.showSettings();
    SettingsPage *page = window.findChild<SettingsPage *>();
    QVERIFY(page != nullptr);

    QComboBox *preset = nullptr;
    QComboBox *model = nullptr;
    for (QComboBox *combo : page->findChildren<QComboBox *>()) {
        if (combo->findData(QStringLiteral("deepseek")) >= 0)
            preset = combo;
        else if (combo->isEditable())
            model = combo;
    }
    QVERIFY(preset != nullptr);
    QVERIFY(model != nullptr);

    const int deepseekIdx = preset->findData(QStringLiteral("deepseek"));
    QVERIFY(deepseekIdx >= 0);
    QVERIFY(!preset->itemIcon(deepseekIdx).isNull()); // 下拉项带图标
    QVERIFY(preset->itemText(deepseekIdx).contains(QStringLiteral("DeepSeek"))); // 正式名称
    preset->setCurrentIndex(deepseekIdx);
    QCOMPARE(model->currentText(), QStringLiteral("deepseek-chat"));
    QVERIFY(model->count() >= 2);
    bool hasBaseUrl = false;
    for (QLineEdit *edit : page->findChildren<QLineEdit *>()) {
        if (edit->text() == QStringLiteral("https://api.deepseek.com/v1")) {
            hasBaseUrl = true;
            QVERIFY(!edit->isVisible()); // 预设模式下隐藏手填字段
        }
    }
    QVERIFY(hasBaseUrl);

    preset->setCurrentIndex(preset->findData(QStringLiteral("custom")));
    QVERIFY(model->count() == 0);
    for (const QString &field : {QStringLiteral("providerName"),
                                 QStringLiteral("providerType"),
                                 QStringLiteral("providerBaseUrl")}) {
        QLineEdit *edit = page->findChild<QLineEdit *>(field);
        QVERIFY(edit != nullptr);
        QVERIFY(edit->isVisible()); // 自定义模式展开手填字段
        QVERIFY(edit->text().isEmpty()); // 且不残留预设值
    }
}

namespace {

struct HttpReply {
    int status = 0;
    QByteArray body;
};

HttpReply bridgeRequest(quint16 port, const QString &token, const QString &method,
                        const QString &path, const QByteArray &body = {})
{
    QTcpSocket sock;
    sock.connectToHost(QHostAddress::LocalHost, port);
    if (!sock.waitForConnected(3000)) {
        qWarning() << "bridge connect failed" << sock.errorString();
        return {};
    }
    QByteArray req = method.toUtf8() + " " + path.toUtf8() + " HTTP/1.1\r\n"
                     + "Host: 127.0.0.1\r\n";
    if (!token.isEmpty())
        req += "Authorization: Bearer " + token.toUtf8() + "\r\n";
    if (!body.isEmpty())
        req += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    req += "Connection: close\r\n\r\n" + body;
    sock.write(req);
    sock.flush();
    QByteArray all;
    for (int i = 0; i < 100; ++i) {
        QCoreApplication::processEvents();
        all += sock.readAll();
        const int sep = all.indexOf("\r\n\r\n");
        if (sep >= 0) {
            const QList<QByteArray> headerLines = QByteArray(all.left(sep)).split('\n');
            int bodyLen = 0;
            for (const QByteArray &h : headerLines) {
                if (h.startsWith("Content-Length:") || h.startsWith("content-length:"))
                    bodyLen = h.split(':').value(1).trimmed().toInt();
            }
            if (all.size() >= sep + 4 + bodyLen || bodyLen == 0) {
                const int status = headerLines.isEmpty()
                                       ? 0 : headerLines.at(0).split(' ').value(1).toInt();
                return {status, all.mid(sep + 4)};
            }
        }
        QTest::qWait(10);
    }
    return {};
}

} // namespace

void TestUiThinking::bridgeServerEndToEnd()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    qputenv("XDG_DATA_HOME", tempDir.path().toUtf8());

    MainWindow window;
    window.setBridgeForced(true, 0); // 临时端口，避免与正在运行的实例冲突
    BridgeServer *bridge = window.bridgeServer();
    QVERIFY(bridge != nullptr);
    QVERIFY(bridge->isRunning());

    QFile f(bridge->bindingFilePath());
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject binding = QJsonDocument::fromJson(f.readAll()).object();
    const quint16 port = static_cast<quint16>(binding.value(QStringLiteral("port")).toInt());
    const QString token = binding.value(QStringLiteral("token")).toString();
    QVERIFY(port > 0);
    QVERIFY(token.size() >= 32);

    // 鉴权：无 token 必须 401
    QCOMPARE(bridgeRequest(port, QString(), "GET", "/api/v1/status").status, 401);

    // 初始状态
    HttpReply status = bridgeRequest(port, token, "GET", "/api/v1/status");
    QCOMPARE(status.status, 200);
    QJsonObject obj = QJsonDocument::fromJson(status.body).object();
    QVERIFY(obj.value(QStringLiteral("fen")).toString().contains(QStringLiteral("/8/")));
    QCOMPARE(obj.value(QStringLiteral("turn")).toString(), QStringLiteral("white"));
    QCOMPARE(obj.value(QStringLiteral("legalMoves")).toArray().size(), 20);
    QVERIFY(!obj.value(QStringLiteral("bridgeOwner")).toBool()); // 尚未调用 new-game

    // SSE 订阅
    QTcpSocket sse;
    sse.connectToHost(QHostAddress::LocalHost, port);
    QVERIFY(sse.waitForConnected(3000));
    sse.write(("GET /api/v1/events HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer "
               + token.toUtf8() + "\r\n\r\n"));
    sse.flush();
    QByteArray sseAll;
    for (int i = 0; i < 100; ++i) {
        QCoreApplication::processEvents();
        sseAll += sse.readAll();
        if (sseAll.contains("event: status"))
            break;
        QTest::qWait(10);
    }
    QVERIFY(sseAll.contains("event: status"));

    // 非法着法拒绝
    QCOMPARE(bridgeRequest(port, token, "POST", "/api/v1/move",
                           R"({"uci":"e2e5"})").status, 400);

    // 合法着法 + SSE 事件
    HttpReply move = bridgeRequest(port, token, "POST", "/api/v1/move",
                                   R"({"uci":"e2e4"})");
    QCOMPARE(move.status, 200);
    obj = QJsonDocument::fromJson(move.body).object();
    QCOMPARE(obj.value(QStringLiteral("lastMoveUci")).toString(), QStringLiteral("e2e4"));
    QCOMPARE(obj.value(QStringLiteral("turn")).toString(), QStringLiteral("black"));
    for (int i = 0; i < 100; ++i) {
        QCoreApplication::processEvents();
        sseAll += sse.readAll();
        if (sseAll.contains("\"actor\":\"bridge\""))
            break;
        QTest::qWait(10);
    }
    QVERIFY(sseAll.contains("event: move"));
    QVERIFY(sseAll.contains("\"uci\":\"e2e4\""));
    QVERIFY(sseAll.contains("\"actor\":\"bridge\""));

    // 聊天消息
    QCOMPARE(bridgeRequest(port, token, "POST", "/api/v1/chat",
                           R"({"message":"hello"})").status, 200);

    // 悔棋
    QCOMPARE(bridgeRequest(port, token, "POST", "/api/v1/undo").status, 200);
    obj = QJsonDocument::fromJson(bridgeRequest(port, token, "GET", "/api/v1/status").body).object();
    QCOMPARE(obj.value(QStringLiteral("turn")).toString(), QStringLiteral("white"));
    QCOMPARE(obj.value(QStringLiteral("lastMoveUci")).toString(), QString());

    // 新局（含 AI 对手配置）
    QCOMPARE(bridgeRequest(port, token, "POST", "/api/v1/move",
                           R"({"uci":"e2e4"})").status, 200);
    QCOMPARE(bridgeRequest(port, token, "POST", "/api/v1/new-game",
                           R"({"aiEnabled":false})").status, 200);
    obj = QJsonDocument::fromJson(bridgeRequest(port, token, "GET", "/api/v1/status").body).object();
    QCOMPARE(obj.value(QStringLiteral("lastMoveUci")).toString(), QString());
    QCOMPARE(obj.value(QStringLiteral("legalMoves")).toArray().size(), 20);
    QVERIFY(obj.value(QStringLiteral("bridgeOwner")).toBool());

    sse.disconnectFromHost();
    window.setBridgeForced(false);
    QVERIFY(!bridge->isRunning());
    QVERIFY(!QFile::exists(bridge->bindingFilePath()));
}

QTEST_MAIN(TestUiThinking)
#include "test_ui_thinking.moc"
