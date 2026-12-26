#include "SettingsManager.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>

#include "DataPaths.h"

SettingsManager::SettingsManager(QObject *parent)
    : QObject(parent)
{
    load();
}

QString SettingsManager::theme() const
{
    return m_theme;
}

void SettingsManager::setTheme(const QString &theme)
{
    if (theme == m_theme)
        return;
    m_theme = theme;
    save();
    emit settingsChanged();
}

bool SettingsManager::showMoveHints() const
{
    return m_showMoveHints;
}

void SettingsManager::setShowMoveHints(bool on)
{
    if (on == m_showMoveHints)
        return;
    m_showMoveHints = on;
    save();
    emit settingsChanged();
}

bool SettingsManager::animationsEnabled() const
{
    return m_animationsEnabled;
}

void SettingsManager::setAnimationsEnabled(bool on)
{
    if (on == m_animationsEnabled)
        return;
    m_animationsEnabled = on;
    save();
    emit settingsChanged();
}

QString SettingsManager::language() const
{
    return m_language;
}

void SettingsManager::setLanguage(const QString &lang)
{
    if (lang == m_language)
        return;
    m_language = lang;
    save();
    emit settingsChanged();
}

bool SettingsManager::bridgeEnabled() const
{
    return m_bridgeEnabled;
}

void SettingsManager::setBridgeEnabled(bool on)
{
    if (on == m_bridgeEnabled)
        return;
    m_bridgeEnabled = on;
    save();
    emit settingsChanged();
}

void SettingsManager::load()
{
    QJsonDocument doc;
    if (!DataPaths::readJson(DataPaths::settingsFile(), doc) || !doc.isObject())
        return;

    const QJsonObject obj = doc.object();
    m_theme = obj["theme"].toString(QStringLiteral("dark"));
    m_showMoveHints = obj["showMoveHints"].toBool(true);
    m_animationsEnabled = obj["animationsEnabled"].toBool(true);
    m_language = obj["language"].toString(QStringLiteral("system"));
    m_bridgeEnabled = obj["bridgeEnabled"].toBool(false);
}

void SettingsManager::save()
{
    QJsonObject obj;
    obj["theme"] = m_theme;
    obj["showMoveHints"] = m_showMoveHints;
    obj["animationsEnabled"] = m_animationsEnabled;
    obj["language"] = m_language;
    obj["bridgeEnabled"] = m_bridgeEnabled;

    DataPaths::writeJsonAtomic(DataPaths::settingsFile(), QJsonDocument(obj));
}
