#pragma once

#include <QString>
#include <QJsonDocument>
#include <QJsonParseError>

// 统一管理用户数据目录。
// 数据存放在系统用户数据目录（QStandardPaths::AppDataLocation），
// 绝不写入项目根目录或 Git 仓库。
//
// Linux:   ~/.local/share/Weqi/
// Windows: %APPDATA%/Weqi/
// macOS:   ~/Library/Application Support/Weqi/
class DataPaths
{
public:
    // 应用数据根目录（自动创建）
    static QString appDataDir();

    // 各子目录（自动创建）
    static QString configDir();   // config/
    static QString gamesDir();    // games/
    static QString profileDir();  // profile/
    static QString savesDir();    // saves/

    // 具体文件路径
    static QString settingsFile();      // config/settings.json
    static QString aiProvidersFile();   // config/ai_providers.json
    static QString playerFile();        // profile/player.json
    static QString currentGameFile();   // saves/current_game.json
    static QString bridgeFile();        // bridge.json（DSH 控制桥凭据，0600）

    // 安全的 JSON 读写：readJson 报告解析错误；writeJsonAtomic 使用 QSaveFile 原子落盘
    static bool readJson(const QString &path, QJsonDocument &doc,
                         QJsonParseError *error = nullptr);
    static bool writeJsonAtomic(const QString &path, const QJsonDocument &doc,
                                bool privatePermissions = false);
};
