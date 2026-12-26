#include "DataPaths.h"

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

QString ensureDir(const QString &path)
{
    QDir().mkpath(path);
    return path;
}

} // namespace

QString DataPaths::appDataDir()
{
    return ensureDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
}

QString DataPaths::configDir()
{
    return ensureDir(appDataDir() + QStringLiteral("/config"));
}

QString DataPaths::gamesDir()
{
    return ensureDir(appDataDir() + QStringLiteral("/games"));
}

QString DataPaths::profileDir()
{
    return ensureDir(appDataDir() + QStringLiteral("/profile"));
}

QString DataPaths::savesDir()
{
    return ensureDir(appDataDir() + QStringLiteral("/saves"));
}

QString DataPaths::settingsFile()
{
    return configDir() + QStringLiteral("/settings.json");
}

QString DataPaths::aiProvidersFile()
{
    return configDir() + QStringLiteral("/ai_providers.json");
}

QString DataPaths::playerFile()
{
    return profileDir() + QStringLiteral("/player.json");
}

QString DataPaths::currentGameFile()
{
    return savesDir() + QStringLiteral("/current_game.json");
}

QString DataPaths::bridgeFile()
{
    return appDataDir() + QStringLiteral("/bridge.json");
}

bool DataPaths::readJson(const QString &path, QJsonDocument &doc, QJsonParseError *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    QJsonParseError localError;
    doc = QJsonDocument::fromJson(file.readAll(), &localError);
    if (error)
        *error = localError;
    return localError.error == QJsonParseError::NoError;
}

bool DataPaths::writeJsonAtomic(const QString &path, const QJsonDocument &doc,
                                bool privatePermissions)
{
    if (path.isEmpty())
        return false;
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir))
        return false;

    QSaveFile file(path);
    if (privatePermissions)
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray data = doc.toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size())
        return false;
    return file.commit();
}
