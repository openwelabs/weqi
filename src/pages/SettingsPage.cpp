#include "SettingsPage.h"

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QPushButton>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QComboBox>
#include <QCheckBox>
#include <QScrollArea>
#include <QMessageBox>
#include <QDateTime>
#include <QUuid>
#include <QSignalBlocker>

#include "MainWindow.h"
#include "UiTheme.h"
#include "ProfileManager.h"
#include "AIProviderManager.h"
#include "AIManager.h"
#include "LanguageManager.h"
#include "ProviderPresets.h"
#include "SettingsManager.h"
#include "BridgeServer.h"

SettingsPage::SettingsPage(MainWindow *window, QWidget *parent)
    : Page(window, parent)
{
    setupUi();
    // Rating 变化后立即刷新显示
    connect(m_window->profile(), &ProfileManager::profileChanged,
            this, [this]() {
                if (m_ratingLabel) {
                    m_ratingLabel->setText(
                        tr("当前 Rating：%1    最佳 Rating：%2")
                            .arg(m_window->profile()->rating())
                            .arg(m_window->profile()->bestRating()));
                }
            });
}

void SettingsPage::setupUi()
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background-color: %1; border: none; }"
        "QScrollArea > QWidget > QWidget { background-color: %1; }")
        .arg(UiTheme::kWindowBg.name()));
    scroll->viewport()->setAutoFillBackground(true);
    scroll->viewport()->setStyleSheet(QStringLiteral(
        "background-color: %1;").arg(UiTheme::kWindowBg.name()));

    auto *content = new QWidget(scroll);
    content->setAutoFillBackground(true);
    content->setStyleSheet(QStringLiteral("background-color: %1;").arg(UiTheme::kWindowBg.name()));
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(40, 32, 40, 40);
    contentLayout->setSpacing(20);

    // 顶部标题栏
    auto *header = new QWidget(content);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(14);

    m_backBtn = UiTheme::createGhostButton(tr("← 首页"), header);
    connect(m_backBtn, &QPushButton::clicked, this, [this]() {
        m_window->showHome();
    });
    headerLayout->addWidget(m_backBtn);

    m_headerTitle = UiTheme::createTitle(tr("设置"), 24, header);
    headerLayout->addWidget(m_headerTitle);
    headerLayout->addStretch(1);
    contentLayout->addWidget(header);

    // ---- 玩家资料卡片 ----
    auto *profileCard = UiTheme::createCard(content);
    auto *profileLayout = new QVBoxLayout(profileCard);
    profileLayout->setContentsMargins(24, 24, 24, 24);
    profileLayout->setSpacing(14);

    m_profileTitle = UiTheme::createSectionLabel(tr("玩家资料"), profileCard);
    profileLayout->addWidget(m_profileTitle);

    m_nameLabel = UiTheme::createMutedLabel(tr("玩家名称"), profileCard);
    profileLayout->addWidget(m_nameLabel);
    m_nameEdit = new QLineEdit(profileCard);
    m_nameEdit->setStyleSheet(UiTheme::inputStyle());
    profileLayout->addWidget(m_nameEdit);

    m_ratingLabel = UiTheme::createMutedLabel(
        tr("当前 Rating：%1    最佳 Rating：%2")
            .arg(m_window->profile()->rating())
            .arg(m_window->profile()->bestRating()),
        profileCard);
    profileLayout->addWidget(m_ratingLabel);

    m_saveProfileBtn = UiTheme::createPrimaryButton(tr("保存资料"), profileCard);
    connect(m_saveProfileBtn, &QPushButton::clicked, this, [this]() {
        const QString name = m_nameEdit->text().trimmed();
        if (!name.isEmpty())
            m_window->profile()->setPlayerName(name);
        m_window->profile()->save();
    });
    profileLayout->addWidget(m_saveProfileBtn);

    contentLayout->addWidget(profileCard);

    // ---- 语言卡片 ----
    auto *languageCard = UiTheme::createCard(content);
    auto *languageLayout = new QVBoxLayout(languageCard);
    languageLayout->setContentsMargins(24, 24, 24, 24);
    languageLayout->setSpacing(14);

    m_languageTitle = UiTheme::createSectionLabel(tr("语言"), languageCard);
    languageLayout->addWidget(m_languageTitle);

    m_languageLabel = UiTheme::createMutedLabel(tr("界面语言"), languageCard);
    languageLayout->addWidget(m_languageLabel);

    m_languageCombo = new QComboBox(languageCard);
    m_languageCombo->setStyleSheet(UiTheme::comboStyle());
    populateLanguageCombo();
    connect(m_languageCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        if (index < 0)
            return;
        const QString code = m_languageCombo->itemData(index).toString();
        if (!code.isEmpty())
            m_window->language()->setLanguage(code);
    });
    languageLayout->addWidget(m_languageCombo);

    contentLayout->addWidget(languageCard);

    // ---- AI Providers 卡片 ----
    auto *aiCard = UiTheme::createCard(content);
    auto *aiLayout = new QVBoxLayout(aiCard);
    aiLayout->setContentsMargins(24, 24, 24, 24);
    aiLayout->setSpacing(14);

    m_aiTitle = UiTheme::createSectionLabel(tr("AI Providers"), aiCard);
    aiLayout->addWidget(m_aiTitle);

    m_aiHint = UiTheme::createMutedLabel(
        tr("下拉选择服务商后只需填 API Key 并选模型；选「自定义」可手填地址。API Key 仅保存在系统用户数据目录。"), aiCard);
    m_aiHint->setWordWrap(true);
    aiLayout->addWidget(m_aiHint);

    m_providerCountLabel = UiTheme::createMutedLabel(QString(), aiCard);
    aiLayout->addWidget(m_providerCountLabel);

    m_providerList = new QListWidget(aiCard);
    m_providerList->setStyleSheet(QStringLiteral(
        "QListWidget { background-color: %1; border: none; border-radius: 12px;"
        " color: %2; font-size: 14px; padding: 8px; }"
        "QListWidget::item { padding: 10px 10px; border-radius: 8px; }"
        "QListWidget::item:selected { background-color: %3; }")
        .arg(UiTheme::kPanelBg.name()).arg(UiTheme::kTitleColor.name()).arg(UiTheme::kAccentSoft.name()));
    m_providerList->setFixedHeight(120);
    aiLayout->addWidget(m_providerList);
    // 仅连接一次，避免 refreshProviders() 反复叠加信号连接
    connect(m_providerList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= m_window->aiProviders()->count())
            return;
        const AIProvider &p = *m_window->aiProviders()->provider(row);
        m_editingIndex = row;
        const QString presetKey = ProviderPresets::keyByBaseUrl(p.baseUrl);
        {
            QSignalBlocker blocker(m_presetCombo);
            const int idx = m_presetCombo->findData(presetKey);
            m_presetCombo->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        applyPreset(presetKey);
        m_providerName->setText(p.name);
        m_providerType->setText(p.provider);
        m_providerBaseUrl->setText(p.baseUrl);
        m_providerApiKey->setText(p.apiKey);
        m_providerModel->setCurrentText(p.model);
        m_gptSpeedCheck->setChecked(!p.gptSpeed.isEmpty());
        populateGptSpeedCombo(p.gptSpeed);
    });

    // 表单
    m_formLabel = UiTheme::createSectionLabel(tr("添加 / 编辑 Provider"), aiCard);
    aiLayout->addWidget(m_formLabel);

    m_presetLabel = UiTheme::createMutedLabel(tr("选择模型提供商"), aiCard);
    aiLayout->addWidget(m_presetLabel);
    m_presetCombo = new QComboBox(aiCard);
    m_presetCombo->setIconSize(QSize(20, 20));
    m_presetCombo->setStyleSheet(UiTheme::comboStyle());
    populatePresetCombo();
    aiLayout->addWidget(m_presetCombo);
    connect(m_presetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        if (index < 0)
            return;
        applyPreset(m_presetCombo->itemData(index).toString());
    });

    // 自定义字段容器：仅选「自定义」时显示，预设模式下隐藏
    m_customFields = new QWidget(aiCard);
    m_customFields->setObjectName(QStringLiteral("customFields"));
    m_customFields->setAutoFillBackground(false);
    m_customFields->setStyleSheet(QStringLiteral("QWidget#customFields { background: transparent; }"));
    auto *customLayout = new QVBoxLayout(m_customFields);
    customLayout->setContentsMargins(0, 0, 0, 0);
    customLayout->setSpacing(10);

    auto addField = [&](QVBoxLayout *target,
                        const QString &labelText, QLineEdit **edit,
                        QLabel **labelOut = nullptr) {
        auto *label = UiTheme::createMutedLabel(labelText, m_customFields);
        target->addWidget(label);
        if (labelOut)
            *labelOut = label;
        *edit = new QLineEdit(m_customFields);
        (*edit)->setStyleSheet(UiTheme::inputStyle());
        target->addWidget(*edit);
    };

    addField(customLayout, tr("名称"), &m_providerName, &m_formNameLabel);
    addField(customLayout, tr("提供商类型"), &m_providerType, &m_formTypeLabel);
    addField(customLayout, QStringLiteral("Base URL"), &m_providerBaseUrl);
    m_providerName->setObjectName(QStringLiteral("providerName"));
    m_providerType->setObjectName(QStringLiteral("providerType"));
    m_providerBaseUrl->setObjectName(QStringLiteral("providerBaseUrl"));
    aiLayout->addWidget(m_customFields);

    auto *apiKeyLabel = UiTheme::createMutedLabel(QStringLiteral("API Key"), aiCard);
    aiLayout->addWidget(apiKeyLabel);
    m_providerApiKey = new QLineEdit(aiCard);
    m_providerApiKey->setStyleSheet(UiTheme::inputStyle());
    aiLayout->addWidget(m_providerApiKey);
    m_providerApiKey->setPlaceholderText(tr("输入 API Key"));
    m_providerApiKey->setEchoMode(QLineEdit::PasswordEchoOnEdit);

    m_formModelLabel = UiTheme::createMutedLabel(tr("模型"), aiCard);
    aiLayout->addWidget(m_formModelLabel);
    m_providerModel = new QComboBox(aiCard);
    m_providerModel->setEditable(true);
    m_providerModel->setStyleSheet(UiTheme::comboStyle());
    aiLayout->addWidget(m_providerModel);

    // 单模型速度设置（随该 Provider 一起保存，并非全局）
    m_gptSpeedCheck = new QCheckBox(tr("设置速度（仅 gpt 模型）"), aiCard);
    m_gptSpeedCheck->setStyleSheet(QStringLiteral(
        "QCheckBox { color: %1; font-size: 14px; spacing: 8px; }"
        "QCheckBox::indicator { width: 18px; height: 18px; border-radius: 5px;"
        " border: 1px solid %2; background-color: %3; }"
        "QCheckBox::indicator:checked { background-color: %4; border-color: %4; }")
        .arg(UiTheme::kTitleColor.name())
        .arg(QStringLiteral("rgba(255,255,255,0.25)"))
        .arg(UiTheme::kPanelBg.name())
        .arg(UiTheme::kAccent.name()));
    m_gptSpeedCheck->setChecked(false);
    aiLayout->addWidget(m_gptSpeedCheck);

    m_gptSpeedCombo = new QComboBox(aiCard);
    m_gptSpeedCombo->setStyleSheet(UiTheme::comboStyle());
    populateGptSpeedCombo(QString());
    m_gptSpeedCombo->setVisible(false);
    aiLayout->addWidget(m_gptSpeedCombo);
    connect(m_gptSpeedCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_gptSpeedCombo->setVisible(on);
    });

    m_fetchModelsBtn = UiTheme::createSecondaryButton(tr("获取模型"), aiCard);
    m_fetchModelsBtn->setVisible(false);
    connect(m_fetchModelsBtn, &QPushButton::clicked, this, &SettingsPage::onFetchModelsClicked);
    aiLayout->addWidget(m_fetchModelsBtn);
    connect(m_window->aiManager(), &AIManager::modelsReady,
            this, &SettingsPage::onModelsFetched);
    connect(m_window->aiManager(), &AIManager::failed,
            this, &SettingsPage::onModelsFetchFailed);

    // 默认选中 DeepSeek，打开设置即可直接填 Key 添加
    const int defaultIdx = m_presetCombo->findData(QStringLiteral("deepseek"));
    if (defaultIdx >= 0) {
        QSignalBlocker blocker(m_presetCombo);
        m_presetCombo->setCurrentIndex(defaultIdx);
    }
    applyPreset(QStringLiteral("deepseek"));

    // 按钮行
    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(12);

    auto collectProvider = [this](const QString &id) -> AIProvider {
        AIProvider p;
        p.id = id;
        p.name = m_providerName->text().trimmed();
        p.provider = m_providerType->text().trimmed();
        p.baseUrl = m_providerBaseUrl->text().trimmed();
        p.apiKey = m_providerApiKey->text().trimmed();
        p.model = m_providerModel->currentText().trimmed();
        p.gptSpeed = m_gptSpeedCheck->isChecked()
                         ? m_gptSpeedCombo->currentData().toString() : QString();
        // 本地 Ollama 等服务可不填 Key
        if (p.apiKey.isEmpty()
            && (p.baseUrl.contains(QStringLiteral("localhost"))
                || p.baseUrl.contains(QStringLiteral("127.0.0.1"))))
            p.apiKey = QStringLiteral("ollama");
        return p;
    };
    auto validateProvider = [this](const AIProvider &p) -> bool {
        if (p.name.isEmpty() || p.baseUrl.isEmpty() || p.model.isEmpty()) {
            QMessageBox::warning(this, tr("提示"), tr("请填写名称、Base URL 与模型。"));
            return false;
        }
        if (p.apiKey.isEmpty()) {
            QMessageBox::warning(this, tr("提示"), tr("请填写 API Key。"));
            return false;
        }
        return true;
    };

    m_addBtn = UiTheme::createPrimaryButton(tr("添加"), aiCard);
    connect(m_addBtn, &QPushButton::clicked, this, [this, collectProvider, validateProvider]() {
        const AIProvider p = collectProvider(QUuid::createUuid().toString(QUuid::WithoutBraces));
        if (!validateProvider(p))
            return;
        m_window->aiProviders()->addProvider(p);
        m_providerApiKey->clear();
        refreshProviders();
    });
    btnRow->addWidget(m_addBtn);

    m_updateBtn = UiTheme::createSecondaryButton(tr("更新所选"), aiCard);
    connect(m_updateBtn, &QPushButton::clicked, this, [this, collectProvider, validateProvider]() {
        if (m_editingIndex < 0 || m_editingIndex >= m_window->aiProviders()->count())
            return;
        const AIProvider old = *m_window->aiProviders()->provider(m_editingIndex);
        const AIProvider p = collectProvider(old.id);
        if (!validateProvider(p))
            return;
        m_window->aiProviders()->updateProvider(m_editingIndex, p);
        refreshProviders();
    });
    btnRow->addWidget(m_updateBtn);

    m_deleteBtn = UiTheme::createGhostButton(tr("删除所选"), aiCard);
    connect(m_deleteBtn, &QPushButton::clicked, this, [this]() {
        if (m_editingIndex < 0 || m_editingIndex >= m_window->aiProviders()->count())
            return;
        m_window->aiProviders()->removeProvider(m_editingIndex);
        m_editingIndex = -1;
        refreshProviders();
    });
    btnRow->addWidget(m_deleteBtn);

    aiLayout->addLayout(btnRow);

    // ---- DSH 联动（本机控制桥）----
    m_bridgeCheck = new QCheckBox(tr("启用 DSH 控制桥（仅本机）"), aiCard);
    m_bridgeCheck->setStyleSheet(QStringLiteral(
        "QCheckBox { color: %1; font-size: 14px; spacing: 8px; }"
        "QCheckBox::indicator { width: 18px; height: 18px; border-radius: 5px;"
        " border: 1px solid %2; background-color: %3; }"
        "QCheckBox::indicator:checked { background-color: %4; border-color: %4; }")
        .arg(UiTheme::kTitleColor.name())
        .arg(QStringLiteral("rgba(255,255,255,0.25)"))
        .arg(UiTheme::kPanelBg.name())
        .arg(UiTheme::kAccent.name()));
    m_bridgeCheck->setChecked(m_window->settings()->bridgeEnabled());
    aiLayout->addWidget(m_bridgeCheck);
    connect(m_bridgeCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_window->settings()->setBridgeEnabled(on);
        updateBridgeStatus();
    });

    m_bridgeStatusLabel = UiTheme::createMutedLabel(QString(), aiCard);
    m_bridgeStatusLabel->setWordWrap(true);
    aiLayout->addWidget(m_bridgeStatusLabel);

    m_testDshBtn = UiTheme::createSecondaryButton(tr("测试 DSH 连接"), aiCard);
    connect(m_testDshBtn, &QPushButton::clicked, this, [this]() {
        if (m_testingDsh || !m_window->aiManager())
            return;
        const ProviderPreset dsh = ProviderPresets::byKey(QStringLiteral("dsh"));
        AIProvider p;
        p.baseUrl = dsh.baseUrl;
        m_testingDsh = true;
        m_testDshBtn->setEnabled(false);
        m_testDshBtn->setText(tr("测试中…"));
        if (!m_window->aiManager()->requestModels(p)) {
            m_testingDsh = false;
            m_testDshBtn->setEnabled(true);
            m_testDshBtn->setText(tr("测试 DSH 连接"));
            QMessageBox::warning(this, tr("提示"), tr("无法启动 DSH 连接测试。"));
        }
    });
    aiLayout->addWidget(m_testDshBtn);
    updateBridgeStatus();

    contentLayout->addWidget(aiCard);
    contentLayout->addStretch(1);

    scroll->setWidget(content);
    rootLayout->addWidget(scroll);
}

void SettingsPage::onShown()
{
    m_nameEdit->setText(m_window->profile()->playerName());
    refreshProviders();
    // 同步语言下拉框当前选中项（跟随系统时显示解析后的语言）
    populateLanguageCombo();
}

void SettingsPage::retranslateUi()
{
    // 顶部标题栏
    if (m_backBtn)
        m_backBtn->setText(tr("← 首页"));
    if (m_headerTitle)
        m_headerTitle->setText(tr("设置"));

    // 玩家资料
    if (m_profileTitle)
        m_profileTitle->setText(tr("玩家资料"));
    if (m_nameLabel)
        m_nameLabel->setText(tr("玩家名称"));
    if (m_ratingLabel)
        m_ratingLabel->setText(
            tr("当前 Rating：%1    最佳 Rating：%2")
                .arg(m_window->profile()->rating())
                .arg(m_window->profile()->bestRating()));
    if (m_saveProfileBtn)
        m_saveProfileBtn->setText(tr("保存资料"));

    // 语言
    if (m_languageTitle)
        m_languageTitle->setText(tr("语言"));
    if (m_languageLabel)
        m_languageLabel->setText(tr("界面语言"));
    populateLanguageCombo();

    // AI Providers
    if (m_aiTitle)
        m_aiTitle->setText(tr("AI Providers"));
    if (m_aiHint)
        m_aiHint->setText(
            tr("下拉选择服务商后只需填 API Key 并选模型；选「自定义」可手填地址。API Key 仅保存在系统用户数据目录。"));
    if (m_gptSpeedCheck)
        m_gptSpeedCheck->setText(tr("设置速度（仅 gpt 模型）"));
    populateGptSpeedCombo(m_gptSpeedCombo ? m_gptSpeedCombo->currentData().toString() : QString());
    if (m_formLabel)
        m_formLabel->setText(tr("添加 / 编辑 Provider"));
    if (m_presetLabel)
        m_presetLabel->setText(tr("选择模型提供商"));
    if (m_formNameLabel)
        m_formNameLabel->setText(tr("名称"));
    if (m_formTypeLabel)
        m_formTypeLabel->setText(tr("提供商类型"));
    if (m_formModelLabel)
        m_formModelLabel->setText(tr("模型"));
    if (m_addBtn)
        m_addBtn->setText(tr("添加"));
    if (m_updateBtn)
        m_updateBtn->setText(tr("更新所选"));
    if (m_deleteBtn)
        m_deleteBtn->setText(tr("删除所选"));
    if (m_fetchModelsBtn)
        m_fetchModelsBtn->setText(tr("获取模型"));
    if (m_bridgeCheck)
        m_bridgeCheck->setText(tr("启用 DSH 控制桥（仅本机）"));
    if (m_testDshBtn && !m_testingDsh)
        m_testDshBtn->setText(tr("测试 DSH 连接"));
    updateBridgeStatus();
    populatePresetCombo();
    refreshProviders();
}

void SettingsPage::populateGptSpeedCombo(const QString &speed)
{
    if (!m_gptSpeedCombo)
        return;
    QSignalBlocker blocker(m_gptSpeedCombo);
    m_gptSpeedCombo->clear();
    m_gptSpeedCombo->addItem(tr("极速"), QStringLiteral("fast"));
    m_gptSpeedCombo->addItem(tr("标准"), QStringLiteral("normal"));
    m_gptSpeedCombo->addItem(tr("深度"), QStringLiteral("deep"));
    const int idx = m_gptSpeedCombo->findData(speed);
    m_gptSpeedCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void SettingsPage::populatePresetCombo()
{
    if (!m_presetCombo)
        return;
    const QString current = m_presetCombo->currentData().toString();
    QSignalBlocker blocker(m_presetCombo);
    m_presetCombo->clear();
    for (const ProviderPreset &p : ProviderPresets::all()) {
        const QString label = (p.key == QStringLiteral("custom")) ? tr("自定义") : p.displayName;
        m_presetCombo->addItem(ProviderPresets::icon(p.key), label, p.key);
    }
    const int idx = m_presetCombo->findData(current);
    m_presetCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void SettingsPage::setCustomFieldsEnabled(bool enabled)
{
    m_providerName->setReadOnly(!enabled);
    m_providerType->setReadOnly(!enabled);
    m_providerBaseUrl->setReadOnly(!enabled);
    m_providerModel->setEditable(true);
}

void SettingsPage::applyPreset(const QString &key)
{
    if (!m_providerName || !m_presetCombo)
        return;
    const ProviderPreset preset = ProviderPresets::byKey(key);
    if (preset.key.isEmpty())
        return;
    if (preset.key == QStringLiteral("custom")) {
        if (m_customFields)
            m_customFields->setVisible(true);
        if (m_fetchModelsBtn)
            m_fetchModelsBtn->setVisible(true);
        setCustomFieldsEnabled(true);
        // 从预设切到自定义时清空预设遗留值；编辑已有 Provider 时由调用方随后回填
        m_providerName->clear();
        m_providerType->clear();
        m_providerBaseUrl->clear();
        m_providerModel->clear();
        m_providerApiKey->setPlaceholderText(tr("输入 API Key"));
        return;
    }
    if (m_customFields)
        m_customFields->setVisible(false);
    if (m_fetchModelsBtn)
        m_fetchModelsBtn->setVisible(preset.key == QStringLiteral("dsh"));
    setCustomFieldsEnabled(false);
    m_providerName->setText(preset.displayName);
    m_providerType->setText(preset.providerType);
    m_providerBaseUrl->setText(preset.baseUrl);
    m_providerModel->clear();
    m_providerModel->addItems(preset.models);
    m_providerModel->setCurrentIndex(0);
    m_providerApiKey->setPlaceholderText(tr("输入 API Key"));
    m_providerApiKey->setFocus();
}

void SettingsPage::populateLanguageCombo()
{
    if (!m_languageCombo)
        return;

    // 记住当前选中值，避免重建时触发切换
    const QString currentSetting = m_window->language()->languageSetting();

    QSignalBlocker blocker(m_languageCombo);
    m_languageCombo->clear();

    // 第一项：跟随系统（显示当前解析语言的本地名称）
    const QString resolved = m_window->language()->currentLanguage();
    m_languageCombo->addItem(tr("跟随系统（%1）").arg(LanguageManager::languageDisplayName(resolved)),
                             QStringLiteral("system"));

    // 其余语言
    const QStringList langs = LanguageManager::supportedLanguages();
    for (const QString &code : langs)
        m_languageCombo->addItem(LanguageManager::languageDisplayName(code), code);

    // 选中当前设置值
    int idx = m_languageCombo->findData(currentSetting);
    if (idx < 0)
        idx = 0;
    m_languageCombo->setCurrentIndex(idx);
}

void SettingsPage::updateBridgeStatus()
{
    if (!m_bridgeStatusLabel || !m_window->bridgeServer())
        return;
    BridgeServer *bridge = m_window->bridgeServer();
    if (bridge->isRunning()) {
        m_bridgeStatusLabel->setText(
            tr("控制桥已启动：127.0.0.1:%1，凭据见 bridge.json（仅本机可访问）")
                .arg(bridge->port()));
    } else {
        m_bridgeStatusLabel->setText(tr("控制桥未启用；DSH 插件可通过 --bridge 启动 Weqi。"));
    }
}

void SettingsPage::onFetchModelsClicked()
{
    if (m_fetchingModels || !m_window->aiManager())
        return;
    const QString baseUrl = m_providerBaseUrl->text().trimmed();
    AIProvider p;
    p.baseUrl = baseUrl;
    p.apiKey = m_providerApiKey->text().trimmed();
    if (baseUrl.isEmpty()) {
        QMessageBox::warning(this, tr("提示"), tr("请先填写 Base URL。"));
        return;
    }
    m_fetchingModels = true;
    m_fetchModelsBtn->setEnabled(false);
    m_fetchModelsBtn->setText(tr("获取中…"));
    if (!m_window->aiManager()->requestModels(p)) {
        m_fetchingModels = false;
        m_fetchModelsBtn->setEnabled(true);
        m_fetchModelsBtn->setText(tr("获取模型"));
        QMessageBox::warning(this, tr("提示"), tr("无法启动模型列表请求。"));
    }
}

void SettingsPage::onModelsFetched(const QStringList &models)
{
    if (m_testingDsh) {
        m_testingDsh = false;
        m_testDshBtn->setEnabled(true);
        m_testDshBtn->setText(tr("测试 DSH 连接"));
        QMessageBox::information(this, tr("提示"),
                                 tr("DSH 连接正常，发现 %1 个模型。").arg(models.size()));
        return;
    }
    if (!m_fetchingModels)
        return;
    m_fetchingModels = false;
    m_fetchModelsBtn->setEnabled(true);
    m_fetchModelsBtn->setText(tr("获取模型"));
    m_providerModel->clear();
    m_providerModel->addItems(models);
    if (models.isEmpty()) {
        QMessageBox::information(this, tr("提示"), tr("未获取到可用模型，请手动填写。"));
    } else {
        m_providerModel->setCurrentIndex(0);
        m_providerModel->showPopup(); // 直接展开下拉菜单供选择
    }
}

void SettingsPage::onModelsFetchFailed(const QString &error)
{
    if (m_testingDsh) {
        m_testingDsh = false;
        m_testDshBtn->setEnabled(true);
        m_testDshBtn->setText(tr("测试 DSH 连接"));
        QMessageBox::warning(this, tr("提示"), tr("DSH 连接失败：%1").arg(error));
        return;
    }
    if (!m_fetchingModels)
        return;
    m_fetchingModels = false;
    m_fetchModelsBtn->setEnabled(true);
    m_fetchModelsBtn->setText(tr("获取模型"));
    QMessageBox::warning(this, tr("提示"), tr("获取模型失败：%1").arg(error));
}

void SettingsPage::refreshProviders()
{
    m_providerList->clear();
    const QVector<AIProvider> &providers = m_window->aiProviders()->providers();
    m_providerCountLabel->setText(tr("已配置 %1 个 Provider").arg(providers.size()));

    for (int i = 0; i < providers.size(); ++i) {
        const AIProvider &p = providers[i];
        auto *item = new QListWidgetItem(
            QStringLiteral("%1  ·  %2  ·  %3").arg(p.name, p.provider, p.model), m_providerList);
        item->setData(Qt::UserRole, i);
    }
}
