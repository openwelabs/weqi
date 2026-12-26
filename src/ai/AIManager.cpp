#include "AIManager.h"

#include <QProcess>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFileInfo>
#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace {

// 清理外部错误/聊天文本：去除控制字符并限制长度，避免 UI 富文本注入或日志污染
QString sanitizeText(const QString &raw, int maxLen = 300)
{
    QString out;
    out.reserve(qMin(raw.size(), maxLen));
    for (const QChar &ch : raw) {
        const ushort u = ch.unicode();
        if (u < 0x20 && u != '\n' && u != '\t')
            continue;
        out += ch;
        if (out.size() >= maxLen)
            break;
    }
    return out;
}

// 从 JSON 响应中提取 UCI 走法与聊天内容。
// 成功：{"ok": true, "move": "e2e4", "message": "..."}
// 失败：{"ok": false, "error": "..."}
bool parseMoveResponse(const QByteArray &data, QString &move, QString &message, QString &error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("JSON 解析失败");
        return false;
    }

    const QJsonObject obj = doc.object();
    if (!obj.value(QStringLiteral("ok")).toBool()) {
        error = sanitizeText(obj.value(QStringLiteral("error")).toString(QObject::tr("AI 请求失败")), 200);
        return false;
    }

    move = obj.value(QStringLiteral("move")).toString().trimmed().toLower();
    static const QRegularExpression uciRe(QStringLiteral("^[a-h][1-8][a-h][1-8][qrbn]?$"));
    if (!uciRe.match(move).hasMatch()) {
        error = QObject::tr("AI 未返回有效走法");
        return false;
    }

    message = sanitizeText(obj.value(QStringLiteral("message")).toString());
    return true;
}

// 拒绝符号链接与全局可写目录下的脚本，降低本地脚本劫持风险
bool isSafeAdapterFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.isSymLink())
        return false;
    const QFileInfo dirInfo(info.absolutePath());
    if (!dirInfo.isDir() || dirInfo.isSymLink())
        return false;
#ifdef _WIN32
    // Windows 使用 ACL 而非 POSIX 权限位；已校验非符号链接与常规文件
    Q_UNUSED(dirInfo);
    return true;
#else
    struct stat st {};
    if (::stat(dirInfo.absoluteFilePath().toUtf8().constData(), &st) != 0)
        return false;
    return (st.st_mode & S_IWOTH) == 0;
#endif
}

} // namespace

AIManager::AIManager(QObject *parent)
    : QObject(parent)
{
#ifdef _WIN32
    // Windows 上 setup-python 提供 python.exe，python3 别名不保证存在
    m_pythonPath = QStringLiteral("python");
#endif
    m_process = new QProcess(this);
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);

    // 清理子进程环境变量，防止外部 PYTHONPATH/PYTHONHOME 劫持模块导入
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("PYTHONPATH"));
    env.remove(QStringLiteral("PYTHONHOME"));
    m_process->setProcessEnvironment(env);

    connect(m_process, &QProcess::started,
            this, &AIManager::onProcessStarted);
    connect(m_process, &QProcess::errorOccurred,
            this, &AIManager::onProcessError);
    connect(m_process, &QProcess::readyReadStandardOutput,
            this, &AIManager::onReadyReadStandardOutput);
    connect(m_process, &QProcess::readyReadStandardError,
            this, [this]() {
                m_stderrBuffer += QString::fromUtf8(m_process->readAllStandardError());
                if (m_stderrBuffer.size() > 2000)
                    m_stderrBuffer.remove(0, m_stderrBuffer.size() - 2000);
            });
    connect(m_process, &QProcess::finished,
            this, &AIManager::onProcessFinished);
    connect(m_timer, &QTimer::timeout,
            this, &AIManager::onTimeout);
}

bool AIManager::requestMove(const AIProvider &provider, const QString &fen,
                            const QString &turn, const QStringList &moveHistory,
                            const QStringList &legalMoves,
                            const QString &lastError,
                            const QString &language,
                            const QString &gptSpeed)
{
    if (m_busy || m_process->state() != QProcess::NotRunning)
        return false;

    // 构造请求 JSON
    QJsonObject providerObj;
    providerObj[QStringLiteral("base_url")] = provider.baseUrl;
    providerObj[QStringLiteral("api_key")] = provider.apiKey;
    providerObj[QStringLiteral("model")] = provider.model;

    QJsonObject gameObj;
    gameObj[QStringLiteral("fen")] = fen;
    gameObj[QStringLiteral("turn")] = turn;

    QJsonArray historyArr;
    for (const QString &m : moveHistory)
        historyArr.append(m);
    gameObj[QStringLiteral("move_history")] = historyArr;

    QJsonArray legalArr;
    for (const QString &m : legalMoves)
        legalArr.append(m);
    gameObj[QStringLiteral("legal_moves")] = legalArr;

    // 上次 AI 选错的走法反馈（用于自动调教重试）
    if (!lastError.isEmpty())
        gameObj[QStringLiteral("last_error")] = lastError;

    // 当前界面语言与总体超时预算（与 Python 端协调，避免 60s 父进程强杀）
    gameObj[QStringLiteral("language")] = language;
    gameObj[QStringLiteral("timeout_ms")] = m_timeoutMs;
    if (!gptSpeed.isEmpty())
        gameObj[QStringLiteral("gpt_speed")] = gptSpeed;

    QJsonObject request;
    request[QStringLiteral("action")] = QStringLiteral("get_ai_move");
    request[QStringLiteral("provider")] = providerObj;
    request[QStringLiteral("game")] = gameObj;

    m_action = Action::Move;
    return startProcess(request, m_timeoutMs);
}

bool AIManager::requestModels(const AIProvider &provider, int timeoutMs)
{
    if (m_busy || m_process->state() != QProcess::NotRunning)
        return false;
    if (provider.baseUrl.trimmed().isEmpty())
        return false;

    QJsonObject providerObj;
    providerObj[QStringLiteral("base_url")] = provider.baseUrl;
    providerObj[QStringLiteral("api_key")] = provider.apiKey;
    QJsonObject request;
    request[QStringLiteral("action")] = QStringLiteral("list_models");
    request[QStringLiteral("provider")] = providerObj;
    request[QStringLiteral("timeout_ms")] = timeoutMs;

    m_action = Action::ListModels;
    return startProcess(request, timeoutMs);
}

bool AIManager::startProcess(const QJsonObject &request, int timeoutMs)
{
    const QString adapterPath = resolveAdapterPath();
    if (adapterPath.isEmpty())
        return false;

    // 全部异步：不调用 waitForStarted 阻塞 UI 线程
    m_pendingPayload = QJsonDocument(request).toJson(QJsonDocument::Compact);
    m_requestTimeoutMs = timeoutMs;
    m_stderrBuffer.clear();
    m_stdoutBuffer.clear();
    m_finalResponse.clear();
    m_busy = true;
    m_process->start(m_pythonPath, QStringList() << adapterPath);
    return true;
}

void AIManager::onReadyReadStandardOutput()
{
    consumeStdoutLines(m_process->readAllStandardOutput());
}

void AIManager::consumeStdoutLines(const QByteArray &chunk)
{
    if (chunk.isEmpty())
        return;
    m_stdoutBuffer += chunk;
    int idx;
    while ((idx = m_stdoutBuffer.indexOf('\n')) >= 0) {
        QByteArray line = m_stdoutBuffer.left(idx).trimmed();
        m_stdoutBuffer.remove(0, idx + 1);
        if (line.isEmpty())
            continue;

        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
            const QJsonObject obj = doc.object();
            if (obj.value(QStringLiteral("event")).toString() == QStringLiteral("thinking")) {
                const QString text = sanitizeText(obj.value(QStringLiteral("text")).toString(), 300);
                if (!text.isEmpty())
                    emit thinkingProgress(text);
                continue;
            }
        }
        // 非进度行视为最终结果行（后到结果覆盖先前行）
        m_finalResponse = line;
    }
}

void AIManager::onProcessStarted()
{
    if (!m_busy)
        return;
    m_process->write(m_pendingPayload);
    m_process->closeWriteChannel();
    m_pendingPayload.clear();
    m_timer->start(m_requestTimeoutMs);
}

void AIManager::onProcessError(QProcess::ProcessError error)
{
    if (!m_busy)
        return;
    if (error == QProcess::FailedToStart) {
        m_busy = false;
        m_timer->stop();
        m_pendingPayload.clear();
        m_stdoutBuffer.clear();
        m_finalResponse.clear();
        emit failed(tr("无法启动 Python（请确认已安装 python3）"));
    }
    // 其他错误（如崩溃）由 finished / timeout 信号统一汇报
}

void AIManager::cancel()
{
    if (!m_busy)
        return;
    // 先清除状态再终止，避免 finished 信号发出伪失败
    m_busy = false;
    m_timer->stop();
    m_pendingPayload.clear();
    m_stdoutBuffer.clear();
    m_finalResponse.clear();
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

void AIManager::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (!m_busy)
        return;
    m_timer->stop();
    m_busy = false;
    m_pendingPayload.clear();

    // 处理末尾无换行的最后一行
    consumeStdoutLines(m_process->readAllStandardOutput());
    if (m_finalResponse.isEmpty() && !m_stdoutBuffer.trimmed().isEmpty())
        m_finalResponse = m_stdoutBuffer.trimmed();

    const QByteArray output = m_finalResponse;
    const QString stderrText = sanitizeText(m_stderrBuffer.trimmed(), 200);

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(output, &parseError);
    const QJsonObject obj = (parseError.error == QJsonParseError::NoError && doc.isObject())
                                ? doc.object() : QJsonObject();

    if (m_action == Action::ListModels) {
        if (obj.value(QStringLiteral("ok")).toBool()) {
            QStringList models;
            const QJsonArray arr = obj.value(QStringLiteral("models")).toArray();
            for (const QJsonValue &v : arr) {
                const QString id = v.toString().trimmed();
                if (!id.isEmpty())
                    models.append(id);
            }
            emit modelsReady(models);
            return;
        }
        emit failed(sanitizeText(
            obj.value(QStringLiteral("error")).toString(tr("获取模型列表失败")), 200));
        return;
    }

    // 解析输出
    QString move;
    QString message;
    QString error;
    if (parseMoveResponse(output, move, message, error)) {
        emit moveReady(move, message);
        return;
    }

    // 适配器协议约定：错误也以 exitCode=1 返回 {"ok": false, "error": "..."}，
    // 应优先展示具体错误，而非笼统的“进程异常退出”。
    if (!obj.isEmpty() && obj.value(QStringLiteral("ok")).toBool() == false) {
        emit failed(sanitizeText(
            obj.value(QStringLiteral("error")).toString(tr("AI 请求失败")), 200));
        return;
    }

    // 进程崩溃 / 被 kill，或无有效 JSON 输出
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        if (!stderrText.isEmpty())
            emit failed(tr("AI 进程异常退出: %1").arg(stderrText));
        else
            emit failed(tr("AI 进程异常退出"));
        return;
    }
    emit failed(error);
}

void AIManager::onTimeout()
{
    if (!m_busy)
        return;
    m_busy = false;
    m_pendingPayload.clear();
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
    emit failed(tr("AI 请求超时"));
}

QString AIManager::resolveAdapterPath() const
{
    if (!m_adapterPath.isEmpty())
        return m_adapterPath;

    // 优先使用可执行文件所在目录下的 ai_adapter/main.py
    const QString exeDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        exeDir + QStringLiteral("/ai_adapter/main.py"),
        exeDir + QStringLiteral("/../ai_adapter/main.py"),
        exeDir + QStringLiteral("/../../ai_adapter/main.py"),
        exeDir + QStringLiteral("/../../../ai_adapter/main.py"),
        exeDir + QStringLiteral("/../../../../ai_adapter/main.py"),
    };
    // Linux 打包安装（RPM/deb）时，适配器位于标准数据目录 /usr/share/<app>/ai_adapter/
    candidates << QStringLiteral("/usr/share/weqi/ai_adapter/main.py");
    for (const QString &path : candidates) {
        const QFileInfo info(path);
        if (isSafeAdapterFile(info.absoluteFilePath()))
            return info.absoluteFilePath();
    }
    return QString();
}
