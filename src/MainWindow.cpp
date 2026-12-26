#include "MainWindow.h"

#include <QStackedWidget>
#include <QPalette>
#include <QPropertyAnimation>
#include <QLinearGradient>

#include "UiTheme.h"
#include "Page.h"
#include "HomePage.h"
#include "NewGamePage.h"
#include "AIOpponentPage.h"
#include "AIVsAIPage.h"
#include "GamePage.h"
#include "HistoryPage.h"
#include "SettingsPage.h"
#include "AboutPage.h"
#include "ProfileManager.h"
#include "SettingsManager.h"
#include "AIProviderManager.h"
#include "GameHistoryManager.h"
#include "StatsManager.h"
#include "AIManager.h"
#include "LanguageManager.h"
#include "BridgeServer.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setupManagers();
    setupPages();
}

void MainWindow::setupManagers()
{
    // 数据管理器
    m_profile = new ProfileManager(this);
    m_settings = new SettingsManager(this);
    m_aiProviders = new AIProviderManager(this);
    m_history = new GameHistoryManager(this);
    m_stats = new StatsManager(this);

    // 各管理器构造时已加载持久化数据，无需重复读取
    // 语言管理（依赖 SettingsManager 持久化语言设置）
    m_language = new LanguageManager(m_settings, this);
    m_language->apply();

    // 战绩从历史动态计算（setHistory 内部已 refresh）
    m_stats->setHistory(m_history);

    // 棋局控制器
    m_controller = new GameController(this);
    // 首次启动即同步界面语言，避免 AI 聊天默认使用英文
    m_controller->setUiLanguage(m_language->currentLanguage());

    // AI 管理器（异步 QProcess 通信）
    m_aiManager = new AIManager(this);
    m_controller->setAIManager(m_aiManager);

    // DSH 控制桥（按需启用，仅监听 127.0.0.1）
    m_bridgeServer = new BridgeServer(this, this);
    auto syncBridge = [this]() {
        if (m_bridgeForced || (m_settings && m_settings->bridgeEnabled())) {
            if (!m_bridgeServer->isRunning())
                m_bridgeServer->start(m_bridgeForced ? m_bridgePort : 31811);
        } else {
            m_bridgeServer->stop();
        }
    };
    syncBridge();
    if (m_settings)
        connect(m_settings, &SettingsManager::settingsChanged, this, syncBridge);
}

void MainWindow::setBridgeForced(bool on, quint16 port)
{
    m_bridgeForced = on;
    m_bridgePort = port;
    if (m_bridgeServer) {
        if (on)
            m_bridgeServer->start(port);
        else if (!m_settings || !m_settings->bridgeEnabled())
            m_bridgeServer->stop();
    }
}

void MainWindow::setupPages()
{
    setWindowTitle(QStringLiteral("Weqi"));
    resize(1080, 760);
    setMinimumSize(760, 600);

    // 深色背景：极轻的斜向色阶，不叠加任何边框或高光
    QLinearGradient bg(QPointF(0, 0), QPointF(1, 1));
    bg.setCoordinateMode(QGradient::ObjectBoundingMode);
    bg.setColorAt(0.0, QColor(0x1B, 0x1C, 0x2A));
    bg.setColorAt(1.0, QColor(0x15, 0x1A, 0x28));
    QPalette pal = palette();
    pal.setBrush(QPalette::Window, QBrush(bg));
    pal.setColor(QPalette::Base, UiTheme::kPanelBg);
    setPalette(pal);

    // 页面导航容器
    m_stack = new QStackedWidget(this);
    m_stack->setAutoFillBackground(true);

    // 创建所有页面
    m_homePage = new HomePage(this, m_stack);
    m_newGamePage = new NewGamePage(this, m_stack);
    m_aiOpponentPage = new AIOpponentPage(this, m_stack);
    m_aiVsAiPage = new AIVsAIPage(this, m_stack);
    m_gamePage = new GamePage(this, m_stack);
    m_historyPage = new HistoryPage(this, m_stack);
    m_settingsPage = new SettingsPage(this, m_stack);
    m_aboutPage = new AboutPage(this, m_stack);

    // 让所有页面自动填充深色背景
    const QList<Page *> pages = {
        m_homePage, m_newGamePage, m_aiOpponentPage, m_aiVsAiPage,
        m_gamePage, m_historyPage, m_settingsPage, m_aboutPage
    };
    for (Page *p : pages)
        p->setAutoFillBackground(true);

    // 界面语言切换时，刷新所有页面文本，并同步 AI 聊天语言
    connect(m_language, &LanguageManager::languageChanged, this, [this](const QString &code) {
        const QList<Page *> allPages = {
            m_homePage, m_newGamePage, m_aiOpponentPage, m_aiVsAiPage,
            m_gamePage, m_historyPage, m_settingsPage, m_aboutPage
        };
        for (Page *p : allPages)
            p->retranslateUi();
        m_controller->setUiLanguage(code);
    });

    m_stack->addWidget(m_homePage);
    m_stack->addWidget(m_newGamePage);
    m_stack->addWidget(m_aiOpponentPage);
    m_stack->addWidget(m_aiVsAiPage);
    m_stack->addWidget(m_gamePage);
    m_stack->addWidget(m_historyPage);
    m_stack->addWidget(m_settingsPage);
    m_stack->addWidget(m_aboutPage);

    setCentralWidget(m_stack);

    // 默认显示首页
    navigateTo(m_homePage);
}

void MainWindow::navigateTo(Page *page)
{
    if (!page)
        return;

    // 通知旧页面隐藏
    if (Page *current = qobject_cast<Page *>(m_stack->currentWidget()))
        current->onHidden();

    m_stack->setCurrentWidget(page);
    page->onShown();

    // 页面切换：线性短距滑入（不用 QGraphicsOpacityEffect，避免 Wayland 黑块）
    auto *anim = new QPropertyAnimation(page, "pos", this);
    anim->setDuration(90);
    anim->setEasingCurve(QEasingCurve::Linear);
    anim->setStartValue(QPoint(10, 0));
    anim->setEndValue(QPoint(0, 0));
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

// ---- 页面导航 ----

void MainWindow::showHome()
{
    navigateTo(m_homePage);
}

void MainWindow::showNewGame()
{
    navigateTo(m_newGamePage);
}

void MainWindow::showAIOpponent()
{
    navigateTo(m_aiOpponentPage);
}

void MainWindow::showAIVsAI()
{
    navigateTo(m_aiVsAiPage);
}

void MainWindow::showGame()
{
    navigateTo(m_gamePage);
}

void MainWindow::showHistory()
{
    navigateTo(m_historyPage);
}

void MainWindow::showSettings()
{
    navigateTo(m_settingsPage);
}

void MainWindow::showAbout()
{
    navigateTo(m_aboutPage);
}

// ---- 对局启动 ----

void MainWindow::startGame(GameMode mode, const QString &opponent,
                           const QString &whiteName, const QString &blackName)
{
    // 非 AI 对局：清除 AI 配置
    m_controller->setAIGame(false, false, AIProvider(), AIProvider());
    m_gamePage->startNewGame(mode, opponent, whiteName, blackName);
    navigateTo(m_gamePage);
}

void MainWindow::startAIGame(GameMode mode, const QString &opponent,
                             const QString &whiteName, const QString &blackName,
                             bool whiteIsAI, bool blackIsAI,
                             const QString &whiteProviderId, const QString &blackProviderId)
{
    // 解析 Provider
    AIProvider whiteProvider;
    AIProvider blackProvider;
    if (whiteIsAI) {
        const AIProvider *p = m_aiProviders->providerById(whiteProviderId);
        if (p)
            whiteProvider = *p;
    }
    if (blackIsAI) {
        const AIProvider *p = m_aiProviders->providerById(blackProviderId);
        if (p)
            blackProvider = *p;
    }

    m_controller->setAIGame(whiteIsAI, blackIsAI, whiteProvider, blackProvider);
    m_gamePage->startNewGame(mode, opponent, whiteName, blackName);
    navigateTo(m_gamePage);
}

void MainWindow::continueGame()
{
    m_gamePage->continueSavedGame();
    navigateTo(m_gamePage);
}
