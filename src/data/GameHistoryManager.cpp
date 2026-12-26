#include "GameHistoryManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>

#include "DataPaths.h"

namespace {

bool isSafeRecordId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]{1,64}$"));
    return re.match(id).hasMatch();
}

} // namespace

GameHistoryManager::GameHistoryManager(QObject *parent)
    : QObject(parent)
{
    load();
}

const GameRecord *GameHistoryManager::at(int index) const
{
    if (index < 0 || index >= m_records.size())
        return nullptr;
    return &m_records.at(index);
}

bool GameHistoryManager::addRecord(const GameRecord &record)
{
    GameRecord rec = record;
    if (!isSafeRecordId(rec.id))
        rec.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

    // 写入文件；失败时不污染内存列表与战绩统计
    const QString path = DataPaths::gamesDir() + QStringLiteral("/") + rec.id + QStringLiteral(".json");
    if (!DataPaths::writeJsonAtomic(path, QJsonDocument(rec.toJson())))
        return false;

    // 插入并保持日期倒序
    m_records.append(rec);
    std::sort(m_records.begin(), m_records.end(),
              [](const GameRecord &a, const GameRecord &b) { return a.date > b.date; });

    emit historyChanged();
    return true;
}

void GameHistoryManager::removeRecord(const QString &id)
{
    if (!isSafeRecordId(id))
        return;
    for (int i = 0; i < m_records.size(); ++i) {
        if (m_records.at(i).id == id) {
            const QString path = DataPaths::gamesDir() + QStringLiteral("/") + id + QStringLiteral(".json");
            if (QFile::exists(path) && !QFile::remove(path))
                return;
            m_records.removeAt(i);
            emit historyChanged();
            return;
        }
    }
}

void GameHistoryManager::clearAll()
{
    for (const GameRecord &rec : m_records) {
        if (!isSafeRecordId(rec.id))
            continue;
        const QString path = DataPaths::gamesDir() + QStringLiteral("/") + rec.id + QStringLiteral(".json");
        if (QFile::exists(path))
            QFile::remove(path);
    }
    m_records.clear();
    emit historyChanged();
}

void GameHistoryManager::load()
{
    m_records.clear();

    const QDir dir(DataPaths::gamesDir());
    const QStringList files = dir.entryList(QStringList() << QStringLiteral("*.json"),
                                            QDir::Files, QDir::Name);
    for (const QString &file : files) {
        const QString stem = QFileInfo(file).completeBaseName();
        if (!isSafeRecordId(stem))
            continue;
        QJsonDocument doc;
        if (!DataPaths::readJson(dir.filePath(file), doc) || !doc.isObject())
            continue;
        const QJsonObject obj = doc.object();
        if (!obj.contains(QStringLiteral("id")) || !obj.contains(QStringLiteral("date")))
            continue;
        GameRecord rec = GameRecord::fromJson(obj);
        rec.id = stem; // 以文件名作为权威 ID，避免 JSON 中的路径字符
        m_records.append(rec);
    }

    std::sort(m_records.begin(), m_records.end(),
              [](const GameRecord &a, const GameRecord &b) { return a.date > b.date; });
}

QVector<GameRecord> GameHistoryManager::recent(int n) const
{
    QVector<GameRecord> result;
    const int take = qMin(n, m_records.size());
    for (int i = 0; i < take; ++i)
        result.append(m_records.at(i));
    return result;
}
