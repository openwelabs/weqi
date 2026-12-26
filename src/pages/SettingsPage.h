#pragma once

#include "Page.h"

class QLineEdit;
class QListWidget;
class QLabel;
class QComboBox;
class QCheckBox;
class QStackedWidget;
class QPushButton;

// 设置页：玩家资料 + 语言 + AI Providers 配置。
class SettingsPage : public Page
{
    Q_OBJECT

public:
    explicit SettingsPage(MainWindow *window, QWidget *parent = nullptr);

    void onShown() override;
    void retranslateUi() override;

private:
    void setupUi();
    void refreshProviders();
    void populateLanguageCombo();
    void applyPreset(const QString &key);
    void setCustomFieldsEnabled(bool enabled);
    void populatePresetCombo();
    void populateGptSpeedCombo(const QString &speed);
    void updateBridgeStatus();
    void onFetchModelsClicked();
    void onModelsFetched(const QStringList &models);
    void onModelsFetchFailed(const QString &error);

    // 顶部标题栏
    QPushButton *m_backBtn = nullptr;
    QLabel *m_headerTitle = nullptr;

    // 玩家资料
    QLabel *m_profileTitle = nullptr;
    QLabel *m_nameLabel = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QLabel *m_ratingLabel = nullptr;
    QPushButton *m_saveProfileBtn = nullptr;

    // 语言
    QLabel *m_languageTitle = nullptr;
    QLabel *m_languageLabel = nullptr;
    QComboBox *m_languageCombo = nullptr;

    // AI Providers
    QLabel *m_aiTitle = nullptr;
    QLabel *m_aiHint = nullptr;
    QListWidget *m_providerList = nullptr;
    QLabel *m_providerCountLabel = nullptr;
    QCheckBox *m_bridgeCheck = nullptr;
    QLabel *m_bridgeStatusLabel = nullptr;
    QPushButton *m_testDshBtn = nullptr;
    bool m_testingDsh = false;
    QCheckBox *m_gptSpeedCheck = nullptr;
    QComboBox *m_gptSpeedCombo = nullptr;
    QLabel *m_formLabel = nullptr;
    QLabel *m_presetLabel = nullptr;
    QComboBox *m_presetCombo = nullptr;
    QWidget *m_customFields = nullptr; // 仅在「自定义」时展开的名称/类型/Base URL 字段
    QLabel *m_formNameLabel = nullptr;
    QLabel *m_formTypeLabel = nullptr;
    QLabel *m_formModelLabel = nullptr;
    QLineEdit *m_providerName = nullptr;
    QLineEdit *m_providerType = nullptr;
    QLineEdit *m_providerBaseUrl = nullptr;
    QLineEdit *m_providerApiKey = nullptr;
    QComboBox *m_providerModel = nullptr;
    QPushButton *m_fetchModelsBtn = nullptr; // 自定义模式下从 /models 拉取模型
    bool m_fetchingModels = false;
    QPushButton *m_addBtn = nullptr;
    QPushButton *m_updateBtn = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    int m_editingIndex = -1;
};
