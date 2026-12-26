#include "GamePage.h"

#include <QWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QFont>
#include <QPushButton>
#include <QListWidget>
#include <QScrollArea>
#include <QTextEdit>
#include <QScrollBar>
#include <QMessageBox>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>
#include <QDir>
#include <QDateTime>
#include <QTimer>
#include <QEvent>
#include <QPropertyAnimation>
#include <QUuid>

#include "MainWindow.h"
#include "ChessBoard.h"
#include "ChessPiece.h"
#include "GameController.h"
#include "MoveHistory.h"
#include "UiTheme.h"
#include "DataPaths.h"
#include "GameHistoryManager.h"
#include "ProfileManager.h"
#include "RatingSystem.h"

namespace {

// 棋盘格坐标 -> 代数记谱（如 e2）
QString squareName(int row, int col)
{
    const QChar file = QChar('a' + col);
    const int rank = 8 - row;
    return QString("%1%2").arg(file).arg(rank);
}

// 棋子类型 -> 显示符号
QString pieceSymbol(PieceType type)
{
    switch (type) {
    case PieceType::Queen:  return QStringLiteral("♕");
    case PieceType::Rook:   return QStringLiteral("♖");
    case PieceType::Bishop: return QStringLiteral("♗");
    case PieceType::Knight: return QStringLiteral("♘");
    default: return QString();
    }
}

} // namespace

GamePage::GamePage(MainWindow *window, QWidget *parent)
    : Page(window, parent)
{
    setupUi();
}

void GamePage::setupUi()
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(28, 20, 28, 28);
    rootLayout->setSpacing(18);

    // ---- 顶部标题栏 ----
    auto *header = new QWidget(this);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(14);

    m_backBtn = UiTheme::createGhostButton(tr("← 首页"), header);
    connect(m_backBtn, &QPushButton::clicked, this, &GamePage::goHome);
    headerLayout->addWidget(m_backBtn);

    m_headerTitle = UiTheme::createTitle(tr("对局"), 20, header);
    headerLayout->addWidget(m_headerTitle);

    headerLayout->addStretch(1);
    rootLayout->addWidget(header);

    // ---- 主体：棋盘 + 右侧信息区 ----
    auto *bodyLayout = new QHBoxLayout();
    bodyLayout->setSpacing(24);

    // 棋盘容器：填满剩余空间，ChessBoard 内部保持正方形
    auto *boardContainer = new QWidget(this);
    auto *boardLayout = new QVBoxLayout(boardContainer);
    boardLayout->setContentsMargins(0, 0, 0, 0);
    boardLayout->setSpacing(10);
    m_board = new ChessBoard(boardContainer);
    boardLayout->addWidget(m_board, 1);
    // AI vs AI 控制条（默认隐藏，仅 AI vs AI 模式显示）
    m_aiVsAiControls = createAIVsAIControls();
    boardLayout->addWidget(m_aiVsAiControls);
    bodyLayout->addWidget(boardContainer, 1);

    // AI 聊天对话框：覆盖在棋盘上，不参与布局。
    // 这样显示/隐藏时不会改变棋盘大小，避免韩语等长文本导致窗口尺寸反复变化。
    m_aiChatDialogWhite = createAIChatDialog(PieceColor::White);
    m_aiChatDialogWhite->setParent(boardContainer);
    m_aiChatDialogBlack = createAIChatDialog(PieceColor::Black);
    m_aiChatDialogBlack->setParent(boardContainer);
    boardContainer->installEventFilter(this);

    // 右侧信息区：外层可滚动，避免窗口较矮时思考面板被布局压扁
    auto *sideScroll = new QScrollArea(this);
    sideScroll->setWidgetResizable(true);
    sideScroll->setFrameShape(QFrame::NoFrame);
    sideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideScroll->setFixedWidth(340);
    sideScroll->setWidget(createSidePanel());
    bodyLayout->addWidget(sideScroll, 0);

    rootLayout->addLayout(bodyLayout, 1);

    // 绑定控制器
    m_board->setController(m_window->controller());

    // 连接信号
    connect(m_board, &ChessBoard::moveMade, this, &GamePage::onMoveMade);
    connect(m_board, &ChessBoard::promotionRequested, this, &GamePage::onPromotionRequired);
    connect(m_window->controller(), &GameController::promotionRequired,
            this, &GamePage::onPromotionRequired);
    connect(m_window->controller(), &GameController::gameStateChanged,
            this, &GamePage::onGameStateChanged);
    connect(m_window->controller(), &GameController::gameOver,
            this, &GamePage::onGameOver);

    // AI 相关信号
    connect(m_window->controller(), &GameController::aiThinkingChanged,
            this, &GamePage::onAIThinkingChanged);
    connect(m_window->controller(), &GameController::aiThinkingProgress,
            this, &GamePage::onAIThinkingProgress);
    connect(m_window->controller(), &GameController::aiRequestFailed,
            this, &GamePage::onAIRequestFailed);
    connect(m_window->controller(), &GameController::aiMessageReady,
            this, &GamePage::onAIMessageReady);
    connect(m_window->controller(), &GameController::aiVsAiStateChanged,
            this, &GamePage::onAIVsAIStateChanged);

    // 初始化信息面板
    updateInfoPanel();
}

QWidget *GamePage::createSidePanel()
{
    auto *panel = new QFrame(this);
    // 宽度需容纳各语言下最长的按钮文本（如乌克兰语"Скасувати хід"），避免截断。
    panel->setFixedWidth(320);
    panel->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 18px; }"
        " QLabel { background: transparent; border: none; }").arg(UiTheme::kPanelBg.name()));

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(14);

    // 面板标题
    m_sectionTitle = UiTheme::createSectionLabel(tr("对局信息"), panel);
    layout->addWidget(m_sectionTitle);

    // 当前回合卡片
    auto *turnCard = createInfoCard(tr("当前回合"), tr("白方"));
    m_turnTitle = turnCard->findChild<QLabel *>(QStringLiteral("titleLabel"));
    m_turnValue = turnCard->findChild<QLabel *>(QStringLiteral("valueLabel"));
    layout->addWidget(turnCard);

    // 对局状态卡片
    auto *statusCard = createInfoCard(tr("对局状态"), tr("进行中"));
    m_statusTitle = statusCard->findChild<QLabel *>(QStringLiteral("titleLabel"));
    m_statusValue = statusCard->findChild<QLabel *>(QStringLiteral("valueLabel"));
    layout->addWidget(statusCard);

    // 最近一步卡片
    auto *lastMoveCard = createInfoCard(tr("最近一步"), QStringLiteral("—"));
    m_lastMoveTitle = lastMoveCard->findChild<QLabel *>(QStringLiteral("titleLabel"));
    m_lastMoveValue = lastMoveCard->findChild<QLabel *>(QStringLiteral("valueLabel"));
    layout->addWidget(lastMoveCard);

    // 棋谱面板
    layout->addWidget(createMovePanel());

    // 操作按钮（悔棋 / 新游戏）
    layout->addWidget(createActionButtons());

    // AI 思考面板（默认隐藏）
    layout->addWidget(createAIThinkingPanel());

    layout->addStretch(1);

    // 底部操作提示
    m_hintLabel = new QLabel(
        tr("点击棋子选中，再点击目标格移动。"), panel);
    m_hintLabel->setWordWrap(true);
    m_hintLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kMutedText.name()));
    layout->addWidget(m_hintLabel);

    return panel;
}

// 创建信息卡片：标题 + 值
QWidget *GamePage::createInfoCard(const QString &title, const QString &value)
{
    auto *card = new QFrame(this);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 14px; }" "QLabel { background: transparent; border: none; }").arg(UiTheme::kCardBg.name()));

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(4);

    auto *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("titleLabel"));
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(10);
    titleLabel->setFont(titleFont);
    titleLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kMutedText.name()));
    layout->addWidget(titleLabel);

    auto *valueLabel = new QLabel(value, card);
    valueLabel->setObjectName(QStringLiteral("valueLabel"));
    QFont valueFont = valueLabel->font();
    valueFont.setPointSize(15);
    valueFont.setBold(true);
    valueLabel->setFont(valueFont);
    valueLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kTitleColor.name()));
    layout->addWidget(valueLabel);

    return card;
}

// 棋谱面板：可滚动的走法列表
QWidget *GamePage::createMovePanel()
{
    auto *card = new QFrame(this);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 14px; }" "QLabel { background: transparent; border: none; }").arg(UiTheme::kCardBg.name()));

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(6);

    m_movePanelTitle = new QLabel(tr("棋谱"), card);
    QFont titleFont = m_movePanelTitle->font();
    titleFont.setPointSize(12);
    titleFont.setBold(true);
    m_movePanelTitle->setFont(titleFont);
    m_movePanelTitle->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kTitleColor.name()));
    layout->addWidget(m_movePanelTitle);

    m_moveList = new QListWidget(card);
    m_moveList->setFixedHeight(180);
    m_moveList->setStyleSheet(QStringLiteral(
        "QListWidget { background-color: %1; border: none; border-radius: 10px;"
        " color: %2; font-size: 13px; padding: 6px; }")
        .arg(UiTheme::kPanelBg.name()).arg(UiTheme::kTitleColor.name()));
    m_moveList->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    layout->addWidget(m_moveList);

    return card;
}

// 操作按钮：悔棋 + 新游戏
QWidget *GamePage::createActionButtons()
{
    auto *card = new QFrame(this);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 14px; }" "QLabel { background: transparent; border: none; }").arg(UiTheme::kCardBg.name()));

    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    m_undoBtn = new QPushButton(tr("悔棋"), card);
    m_undoBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: %2; border: none;"
        " border-radius: 10px; padding: 10px 0; font-size: 14px; font-weight: bold; }"
        "QPushButton:hover { background-color: %3; }")
        .arg(UiTheme::kAccent.name()).arg(UiTheme::kTitleColor.name()).arg(QStringLiteral("#5AC85E")));
    connect(m_undoBtn, &QPushButton::clicked, this, &GamePage::onUndoClicked);
    layout->addWidget(m_undoBtn, 1);

    m_newGameBtn = new QPushButton(tr("新游戏"), card);
    m_newGameBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: %2; border: none;"
        " border-radius: 10px; padding: 10px 0; font-size: 14px; font-weight: bold; }"
        "QPushButton:hover { background-color: %3; }")
        .arg(UiTheme::kCardBg.name()).arg(UiTheme::kTitleColor.name()).arg(UiTheme::kAccentSoft.name()));
    connect(m_newGameBtn, &QPushButton::clicked, this, &GamePage::onNewGameClicked);
    layout->addWidget(m_newGameBtn, 1);

    return card;
}

// 升变选择覆盖层：显示在棋盘上方，提供 ♕♖♗♘ 四个选择
QWidget *GamePage::createPromotionOverlay()
{
    auto *overlay = new QWidget(this);
    overlay->setStyleSheet(QStringLiteral(
        "QWidget { background-color: %1; border-radius: 18px; }").arg(UiTheme::kOverlayBg.name()));
    overlay->hide();

    auto *layout = new QVBoxLayout(overlay);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    m_promotionTitle = new QLabel(tr("选择升变棋子"), overlay);
    QFont titleFont = m_promotionTitle->font();
    titleFont.setPointSize(16);
    titleFont.setBold(true);
    m_promotionTitle->setFont(titleFont);
    m_promotionTitle->setAlignment(Qt::AlignCenter);
    m_promotionTitle->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kTitleColor.name()));
    layout->addWidget(m_promotionTitle);

    auto *row = new QHBoxLayout();
    row->setSpacing(12);

    const PieceType types[] = { PieceType::Queen, PieceType::Rook,
                                PieceType::Bishop, PieceType::Knight };
    for (PieceType type : types) {
        auto *btn = new QPushButton(pieceSymbol(type), overlay);
        btn->setFixedSize(64, 64);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; color: %2; border: none;"
            " border-radius: 12px; font-size: 34px; }"
            "QPushButton:hover { background-color: %3; }")
            .arg(UiTheme::kCardBg.name()).arg(UiTheme::kTitleColor.name()).arg(UiTheme::kAccentSoft.name()));
        connect(btn, &QPushButton::clicked, this, [this, type]() {
            onPromotionChosen(type);
        });
        row->addWidget(btn);
    }

    layout->addLayout(row);
    return overlay;
}

// 结算覆盖层：显示将死/和棋结果与操作按钮
QWidget *GamePage::createSettlementOverlay()
{
    auto *overlay = new QWidget(this);
    overlay->setStyleSheet(QStringLiteral(
        "QWidget { background-color: %1; border-radius: 18px; }").arg(UiTheme::kOverlayBg.name()));
    overlay->hide();

    auto *layout = new QVBoxLayout(overlay);
    layout->setContentsMargins(32, 32, 32, 32);
    layout->setSpacing(14);

    m_settlementTitle = new QLabel(overlay);
    QFont titleFont = m_settlementTitle->font();
    titleFont.setPointSize(28);
    titleFont.setBold(true);
    m_settlementTitle->setFont(titleFont);
    m_settlementTitle->setAlignment(Qt::AlignCenter);
    m_settlementTitle->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kTitleColor.name()));
    layout->addWidget(m_settlementTitle);

    m_settlementSubtitle = new QLabel(overlay);
    QFont subFont = m_settlementSubtitle->font();
    subFont.setPointSize(14);
    m_settlementSubtitle->setFont(subFont);
    m_settlementSubtitle->setAlignment(Qt::AlignCenter);
    m_settlementSubtitle->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kMutedText.name()));
    layout->addWidget(m_settlementSubtitle);

    auto *row = new QHBoxLayout();
    row->setSpacing(12);

    m_settlementNewGameBtn = new QPushButton(tr("新游戏"), overlay);
    m_settlementNewGameBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: %2; border: none;"
        " border-radius: 10px; padding: 10px 24px; font-size: 14px; font-weight: bold; }"
        "QPushButton:hover { background-color: %3; }")
        .arg(UiTheme::kAccent.name()).arg(UiTheme::kTitleColor.name()).arg(QStringLiteral("#5AC85E")));
    connect(m_settlementNewGameBtn, &QPushButton::clicked, this, &GamePage::onNewGameClicked);
    row->addWidget(m_settlementNewGameBtn);

    m_settlementViewBtn = new QPushButton(tr("查看棋谱"), overlay);
    m_settlementViewBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: %2; border: none;"
        " border-radius: 10px; padding: 10px 24px; font-size: 14px; font-weight: bold; }"
        "QPushButton:hover { background-color: %3; }")
        .arg(UiTheme::kCardBg.name()).arg(UiTheme::kTitleColor.name()).arg(UiTheme::kAccentSoft.name()));
    connect(m_settlementViewBtn, &QPushButton::clicked, this, &GamePage::onViewGameClicked);
    row->addWidget(m_settlementViewBtn);

    layout->addLayout(row);
    return overlay;
}

// AI 思考面板：显示 AI 名称/模型、思考动画与取消按钮
QWidget *GamePage::createAIThinkingPanel()
{
    auto *panel = new QFrame(this);
    m_aiThinkingPanel = panel; // 必须保存成员指针，否则 onAIThinkingChanged 无法控制显隐
    panel->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 14px; }" "QLabel { background: transparent; border: none; }").arg(UiTheme::kCardBg.name()));
    panel->hide();

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(6);

    // 思考状态标题（带动态省略号）
    m_aiThinkingLabel = new QLabel(tr("AI 思考中…"), panel);
    QFont titleFont = m_aiThinkingLabel->font();
    titleFont.setPointSize(14);
    titleFont.setBold(true);
    m_aiThinkingLabel->setFont(titleFont);
    m_aiThinkingLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kAccent.name()));
    layout->addWidget(m_aiThinkingLabel);

    // AI 名称与模型
    m_aiThinkingModelLabel = new QLabel(panel);
    QFont modelFont = m_aiThinkingModelLabel->font();
    modelFont.setPointSize(11);
    m_aiThinkingModelLabel->setFont(modelFont);
    m_aiThinkingModelLabel->setWordWrap(true);
    m_aiThinkingModelLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kMutedText.name()));
    layout->addWidget(m_aiThinkingModelLabel);

    // 实时思考/回复片段（纯文本可滚动区域，固定高度避免被侧栏挤压）
    m_aiThinkingDetail = new QTextEdit(panel);
    m_aiThinkingDetail->setReadOnly(true);
    m_aiThinkingDetail->setAcceptRichText(false);
    m_aiThinkingDetail->setFixedHeight(96);
    m_aiThinkingDetail->setStyleSheet(QStringLiteral(
        "QTextEdit { background-color: %1; color: %2; border: none; font-size: 11px; }")
        .arg(UiTheme::kCardBg.name()).arg(UiTheme::kTitleColor.name()));
    layout->addWidget(m_aiThinkingDetail);

    // 取消按钮
    m_cancelAIButton = new QPushButton(tr("取消"), panel);
    m_cancelAIButton->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: %1; color: %2; border: none;"
        " border-radius: 10px; padding: 8px 0; font-size: 13px; font-weight: bold; }"
        "QPushButton:hover { background-color: %3; }")
        .arg(UiTheme::kDanger.name()).arg(UiTheme::kTitleColor.name()).arg(QStringLiteral("#F08A7A")));
    connect(m_cancelAIButton, &QPushButton::clicked, this, &GamePage::onCancelAIClicked);
    layout->addWidget(m_cancelAIButton);

    // 思考动画定时器（循环省略号）
    m_aiThinkingAnimTimer = new QTimer(this);
    m_aiThinkingAnimTimer->setInterval(400);
    connect(m_aiThinkingAnimTimer, &QTimer::timeout, this, [this]() {
        m_aiThinkingDotCount = (m_aiThinkingDotCount + 1) % 4;
        QString dots;
        for (int i = 0; i < m_aiThinkingDotCount; ++i)
            dots += QChar('.');
        m_aiThinkingLabel->setText(tr("AI 思考中%1").arg(dots));
    });

    return panel;
}

// AI 聊天对话框：棋盘上方/下方的一张轻量信息卡，显示模型名 + 一句聊天内容。
// 白方与黑方各一个，通过 color 区分。默认隐藏，仅在 AI 走法合法并执行后淡入显示，随后淡出。
QWidget *GamePage::createAIChatDialog(PieceColor color)
{
    auto *dialog = new QFrame(this);
    dialog->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 14px; }" "QLabel { background: transparent; border: none; }").arg(UiTheme::kCardBg.name()));
    dialog->hide();

    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(4);

    // 标题：当前 AI 模型名（动态更新）
    auto *titleLabel = new QLabel(dialog);
    titleLabel->setTextFormat(Qt::PlainText);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(11);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    titleLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kAccent.name()));
    layout->addWidget(titleLabel);

    // 消息内容
    auto *msgLabel = new QLabel(dialog);
    msgLabel->setTextFormat(Qt::PlainText);
    QFont msgFont = msgLabel->font();
    msgFont.setPointSize(13);
    msgLabel->setFont(msgFont);
    msgLabel->setWordWrap(true);
    msgLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kTitleColor.name()));
    layout->addWidget(msgLabel);

    // 绑定到对应方
    if (color == PieceColor::White) {
        m_aiChatTitleWhite = titleLabel;
        m_aiChatMessageWhite = msgLabel;
    } else {
        m_aiChatTitleBlack = titleLabel;
        m_aiChatMessageBlack = msgLabel;
    }

    return dialog;
}

// AI vs AI 控制条：Start / Pause / Resume / Stop 四个按钮。
// 仅在 AI vs AI 模式下显示，用于控制自动对战流程。
QWidget *GamePage::createAIVsAIControls()
{
    auto *card = new QFrame(this);
    card->setStyleSheet(QStringLiteral(
        "QFrame { background-color: %1; border-radius: 14px; }" "QLabel { background: transparent; border: none; }").arg(UiTheme::kCardBg.name()));
    card->hide();

    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto makeBtn = [this, card](const QString &text) {
        auto *btn = new QPushButton(text, card);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; color: %2; border: none;"
            " border-radius: 10px; padding: 8px 0; font-size: 13px; font-weight: bold; }"
            "QPushButton:hover { background-color: %3; }"
            "QPushButton:disabled { color: %4; background-color: %5; }")
            .arg(UiTheme::kAccent.name()).arg(UiTheme::kTitleColor.name())
            .arg(QStringLiteral("#5AC85E")).arg(UiTheme::kMutedText.name())
            .arg(UiTheme::kPanelBg.name()));
        return btn;
    };

    m_aiVsAiStartBtn = makeBtn(tr("开始"));
    connect(m_aiVsAiStartBtn, &QPushButton::clicked, this, &GamePage::onAIVsAIStartClicked);
    layout->addWidget(m_aiVsAiStartBtn, 1);

    m_aiVsAiPauseBtn = makeBtn(tr("暂停"));
    connect(m_aiVsAiPauseBtn, &QPushButton::clicked, this, &GamePage::onAIVsAIPauseClicked);
    layout->addWidget(m_aiVsAiPauseBtn, 1);

    m_aiVsAiResumeBtn = makeBtn(tr("继续"));
    connect(m_aiVsAiResumeBtn, &QPushButton::clicked, this, &GamePage::onAIVsAIResumeClicked);
    layout->addWidget(m_aiVsAiResumeBtn, 1);

    m_aiVsAiStopBtn = makeBtn(tr("停止"));
    connect(m_aiVsAiStopBtn, &QPushButton::clicked, this, &GamePage::onAIVsAIStopClicked);
    layout->addWidget(m_aiVsAiStopBtn, 1);

    return card;
}

// ---- 对局流程 ----

void GamePage::startNewGame(GameMode mode, const QString &opponent,
                            const QString &whiteName, const QString &blackName)
{
    m_mode = mode;
    m_opponent = opponent;
    m_whiteName = whiteName;
    m_blackName = blackName;

    // 在 AI 首步之前设置朝向，确保动画使用正确坐标
    updateBoardOrientation();
    m_window->controller()->newGame();
    hideSettlement();
    if (m_aiThinkingPanel)
        m_aiThinkingPanel->hide();
    m_aiThinkingDetailText.clear();
    if (m_aiThinkingDetail)
        m_aiThinkingDetail->clear();
    if (m_aiChatDialogWhite)
        m_aiChatDialogWhite->hide();
    if (m_aiChatDialogBlack)
        m_aiChatDialogBlack->hide();

    // AI vs AI 模式：显示控制条，初始为 Stopped（等待 Start）
    if (m_aiVsAiControls) {
        m_aiVsAiControls->setVisible(m_mode == GameMode::AIVsAI);
        if (m_mode == GameMode::AIVsAI)
            onAIVsAIStateChanged(false, false);
    }

    updateInfoPanel();
    updateMovePanel();
}

void GamePage::continueSavedGame()
{
    // 读取 saves/current_game.json
    QJsonDocument doc;
    if (!DataPaths::readJson(DataPaths::currentGameFile(), doc) || !doc.isObject())
        return;
    const QJsonObject obj = doc.object();

    const QString fen = obj.value(QStringLiteral("fen")).toString();
    if (fen.isEmpty())
        return;

    // 恢复对局元信息
    m_mode = static_cast<GameMode>(obj.value(QStringLiteral("mode")).toInt(0));
    m_opponent = obj.value(QStringLiteral("opponent")).toString();
    m_whiteName = obj.value(QStringLiteral("whiteName")).toString();
    m_blackName = obj.value(QStringLiteral("blackName")).toString();

    // 恢复 AI 对局配置（通过 Provider ID 查找，避免把 API Key 重复写入存档）
    GameController *controller = m_window->controller();
    const bool whiteIsAI = obj.value(QStringLiteral("whiteIsAI")).toBool(false);
    const bool blackIsAI = obj.value(QStringLiteral("blackIsAI")).toBool(false);
    AIProvider whiteProvider;
    AIProvider blackProvider;
    if (whiteIsAI) {
        const AIProvider *p = m_window->aiProviders()->providerById(
            obj.value(QStringLiteral("whiteProviderId")).toString());
        if (p)
            whiteProvider = *p;
    }
    if (blackIsAI) {
        const AIProvider *p = m_window->aiProviders()->providerById(
            obj.value(QStringLiteral("blackProviderId")).toString());
        if (p)
            blackProvider = *p;
    }
    controller->setAIGame(whiteIsAI, blackIsAI, whiteProvider, blackProvider);
    updateBoardOrientation();

    // 优先使用完整走法列表恢复棋谱与重复局面；旧存档回退到 FEN
    const QJsonArray movesArr = obj.value(QStringLiteral("moves")).toArray();
    bool restored = false;
    if (!movesArr.isEmpty()) {
        QStringList uciMoves;
        for (const QJsonValue &v : movesArr) {
            if (!v.isString())
                return;
            uciMoves.append(v.toString());
        }
        restored = controller->loadGame(obj.value(QStringLiteral("startFen")).toString(), uciMoves);
    } else {
        restored = controller->loadFen(fen);
    }
    if (!restored)
        return;

    // 成功恢复后清除存档，避免首页常驻无法继续的卡片
    clearSavedGame();
    hideSettlement();
    if (m_aiThinkingPanel)
        m_aiThinkingPanel->hide();
    m_aiThinkingDetailText.clear();
    if (m_aiThinkingDetail)
        m_aiThinkingDetail->clear();
    if (m_promotionOverlay)
        m_promotionOverlay->hide();
    if (m_aiChatDialogWhite)
        m_aiChatDialogWhite->hide();
    if (m_aiChatDialogBlack)
        m_aiChatDialogBlack->hide();
    if (m_aiVsAiControls)
        m_aiVsAiControls->setVisible(m_mode == GameMode::AIVsAI);
    onAIVsAIStateChanged(false, false);
    updateInfoPanel();
    updateMovePanel();
}

void GamePage::goHome()
{
    // 仅当对局进行中且已有走法时保存进度，避免空棋盘生成存档
    GameController *controller = m_window->controller();
    if (controller->result() == GameController::Result::Ongoing
        && !controller->history().isEmpty())
        saveCurrentGame();
    m_window->showHome();
}

void GamePage::onShown()
{
    updateBoardOrientation();
    updateInfoPanel();
    updateMovePanel();
}

void GamePage::updateBoardOrientation()
{
    if (!m_board || !m_window->controller())
        return;
    // 人机对战中 AI 执白（玩家执黑）时翻转棋盘，让黑棋显示在下方
    const GameController *controller = m_window->controller();
    const bool humanPlaysBlack = (m_mode == GameMode::HumanVsAI && controller->isWhiteAI());
    m_board->setFlipped(humanPlaysBlack);
}

bool GamePage::eventFilter(QObject *watched, QEvent *event)
{
    // 棋盘容器尺寸变化时，把 AI 聊天对话框覆盖在棋盘上（不参与布局，
    // 避免显示/隐藏时改变棋盘大小，导致韩语等长文本下窗口尺寸反复变化）。
    if (watched == m_board->parentWidget() && event->type() == QEvent::Resize) {
        const QPoint boardTopLeft = m_board->mapTo(m_board->parentWidget(), QPoint(0, 0));
        const QSize boardSize = m_board->size();
        const int margin = 8;
        if (m_aiChatDialogWhite) {
            const int h = m_aiChatDialogWhite->sizeHint().height();
            m_aiChatDialogWhite->setGeometry(
                boardTopLeft.x(), boardTopLeft.y() + margin,
                boardSize.width(), h);
        }
        if (m_aiChatDialogBlack) {
            const int h = m_aiChatDialogBlack->sizeHint().height();
            m_aiChatDialogBlack->setGeometry(
                boardTopLeft.x(), boardTopLeft.y() + boardSize.height() - margin - h,
                boardSize.width(), h);
        }
    }
    return Page::eventFilter(watched, event);
}

void GamePage::retranslateUi()
{
    // 顶部标题栏
    if (m_backBtn)
        m_backBtn->setText(tr("← 首页"));
    if (m_headerTitle)
        m_headerTitle->setText(tr("对局"));

    // 信息面板
    if (m_sectionTitle)
        m_sectionTitle->setText(tr("对局信息"));
    if (m_turnTitle)
        m_turnTitle->setText(tr("当前回合"));
    if (m_statusTitle)
        m_statusTitle->setText(tr("对局状态"));
    if (m_lastMoveTitle)
        m_lastMoveTitle->setText(tr("最近一步"));
    if (m_hintLabel)
        m_hintLabel->setText(tr("点击棋子选中，再点击目标格移动。"));

    // 棋谱面板
    if (m_movePanelTitle)
        m_movePanelTitle->setText(tr("棋谱"));

    // 操作按钮
    if (m_undoBtn)
        m_undoBtn->setText(tr("悔棋"));
    if (m_newGameBtn)
        m_newGameBtn->setText(tr("新游戏"));

    // 升变覆盖层
    if (m_promotionTitle)
        m_promotionTitle->setText(tr("选择升变棋子"));

    // 结算覆盖层按钮
    if (m_settlementNewGameBtn)
        m_settlementNewGameBtn->setText(tr("新游戏"));
    if (m_settlementViewBtn)
        m_settlementViewBtn->setText(tr("查看棋谱"));

    // AI 思考面板（落子后保留内容时标题显示“AI 思考过程”）
    if (m_aiThinkingLabel) {
        const bool stillThinking = m_cancelAIButton && m_cancelAIButton->isVisible();
        m_aiThinkingLabel->setText(stillThinking ? tr("AI 思考中…") : tr("AI 思考过程"));
    }
    if (m_cancelAIButton)
        m_cancelAIButton->setText(tr("取消"));

    // AI 失败覆盖层
    if (m_aiErrorTitle)
        m_aiErrorTitle->setText(tr("AI 请求失败"));
    if (m_aiErrorRetryBtn)
        m_aiErrorRetryBtn->setText(tr("重试"));
    if (m_aiErrorCancelBtn)
        m_aiErrorCancelBtn->setText(tr("取消"));

    // AI vs AI 控制按钮
    if (m_aiVsAiStartBtn)
        m_aiVsAiStartBtn->setText(tr("开始"));
    if (m_aiVsAiPauseBtn)
        m_aiVsAiPauseBtn->setText(tr("暂停"));
    if (m_aiVsAiResumeBtn)
        m_aiVsAiResumeBtn->setText(tr("继续"));
    if (m_aiVsAiStopBtn)
        m_aiVsAiStopBtn->setText(tr("停止"));

    // 结算覆盖层显示时同步刷新文案
    if (m_settlementOverlay && m_settlementOverlay->isVisible()
        && m_lastSettlementResult != GameController::Result::Ongoing) {
        updateSettlementText(m_lastSettlementResult, m_lastSettlementReason);
    }
    if (m_aiErrorOverlay && m_aiErrorOverlay->isVisible() && m_aiErrorLabel)
        m_aiErrorLabel->setText(m_lastAIError.isEmpty() ? tr("未知错误") : m_lastAIError);

    // 动态值（回合/状态/最近一步）重新刷新
    updateInfoPanel();
    updateMovePanel();
}

// ---- 信号槽 ----

void GamePage::onMoveMade(int fromRow, int fromCol, int toRow, int toCol)
{
    // 更新最近一步
    const QString move = QStringLiteral("%1 → %2")
                             .arg(squareName(fromRow, fromCol))
                             .arg(squareName(toRow, toCol));
    if (m_lastMoveValue)
        m_lastMoveValue->setText(move);

    // 更新棋谱面板
    updateMovePanel();

    // 回合状态由控制器维护
    updateInfoPanel();
}

void GamePage::onPromotionRequired(int fromRow, int fromCol, int toRow, int toCol)
{
    m_promotionFromRow = fromRow;
    m_promotionFromCol = fromCol;
    m_promotionToRow = toRow;
    m_promotionToCol = toCol;

    if (!m_promotionOverlay) {
        m_promotionOverlay = createPromotionOverlay();
        m_promotionOverlay->setParent(this);
    }
    // 覆盖在棋盘区域中央
    const QRect boardGeo = m_board->geometry();
    const QPoint boardTopLeft = m_board->mapTo(this, QPoint(0, 0));
    m_promotionOverlay->setGeometry(QRect(boardTopLeft, boardGeo.size()));
    m_promotionOverlay->raise();
    m_promotionOverlay->show();
}

void GamePage::onPromotionChosen(PieceType type)
{
    if (m_promotionOverlay)
        m_promotionOverlay->hide();
    m_window->controller()->completePromotion(type);
}

void GamePage::onGameStateChanged()
{
    updateInfoPanel();
    updateMovePanel();
}

void GamePage::onGameOver(GameController::Result result, const QString &reason)
{
    // 保存对局记录并应用 Rating 变化
    saveGame(result, reason);
    showSettlement(result, reason);
}

void GamePage::onUndoClicked()
{
    if (m_promotionOverlay)
        m_promotionOverlay->hide();
    m_window->controller()->undo();
}

void GamePage::onNewGameClicked()
{
    // 若对局已结束，直接开始新游戏；否则弹出确认对话框
    if (m_window->controller()->result() != GameController::Result::Ongoing) {
        m_window->controller()->newGame();
        hideSettlement();
        return;
    }

    const auto ret = QMessageBox::question(
        this, tr("新游戏"),
        tr("确定要开始新游戏吗？当前对局进度将丢失。"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret == QMessageBox::Yes) {
        m_window->controller()->newGame();
        hideSettlement();
    }
}

void GamePage::onViewGameClicked()
{
    // 查看棋谱：滚动到棋谱面板并高亮
    if (m_moveList) {
        m_moveList->setFocus();
        m_moveList->scrollToBottom();
    }
    hideSettlement();
}

// ---- AI 相关 ----

void GamePage::onAIThinkingChanged(bool thinking, const QString &name, const QString &model)
{
    if (!m_aiThinkingPanel)
        return;

    if (thinking) {
        // 显示 AI 名称与模型
        QString modelText = model;
        if (modelText.isEmpty())
            modelText = tr("未知模型");
        m_aiThinkingModelLabel->setText(
            QStringLiteral("%1  ·  %2").arg(name, modelText));

        // 同步更新聊天对话框标题：优先使用用户填写的 Provider 名称（"名称"字段），
        // 其次模型 API 名，最后回退到 "AI"。不自动从 Provider 类型推断。
        const QString title = !name.isEmpty() ? name
                            : (!model.isEmpty() ? model
                            : tr("AI"));

        // 根据当前回合方更新对应聊天框标题
        GameController *controller = m_window->controller();
        if (controller && controller->currentTurn() == PieceColor::White) {
            m_aiChatModelNameWhite = title;
            if (m_aiChatTitleWhite)
                m_aiChatTitleWhite->setText(title);
        } else {
            m_aiChatModelNameBlack = title;
            if (m_aiChatTitleBlack)
                m_aiChatTitleBlack->setText(title);
        }

        m_aiThinkingDotCount = 0;
        m_aiThinkingLabel->setText(tr("AI 思考中"));
        if (m_cancelAIButton)
            m_cancelAIButton->show();
        m_aiThinkingDetailText = tr("等待 AI 输出…");
        if (m_aiThinkingDetail)
            m_aiThinkingDetail->setPlainText(m_aiThinkingDetailText);
        m_aiThinkingPanel->show();
        m_aiThinkingAnimTimer->start();
    } else {
        // 落子后保留最后一次思考内容，方便查看；仅停止动画并隐藏取消按钮
        m_aiThinkingAnimTimer->stop();
        if (m_cancelAIButton)
            m_cancelAIButton->hide();
        if (m_aiThinkingLabel)
            m_aiThinkingLabel->setText(tr("AI 思考过程"));
    }
}

void GamePage::onAIThinkingProgress(const QString &text)
{
    if (!m_aiThinkingDetail)
        return;
    if (text.isEmpty()) {
        m_aiThinkingDetailText.clear();
        m_aiThinkingDetail->clear();
        return;
    }
    // 首条真实进度替换占位提示，避免拼出“等待 AI 输出…正在请求…”
    if (m_aiThinkingDetailText == tr("等待 AI 输出…"))
        m_aiThinkingDetailText.clear();
    m_aiThinkingDetailText += text;
    // 只保留尾部 600 字符，避免长思考链撑大面板
    constexpr int kMaxThinkingChars = 600;
    if (m_aiThinkingDetailText.size() > kMaxThinkingChars) {
        m_aiThinkingDetailText.remove(0, m_aiThinkingDetailText.size() - kMaxThinkingChars);
        m_aiThinkingDetail->setPlainText(QStringLiteral("…") + m_aiThinkingDetailText);
    } else {
        m_aiThinkingDetail->setPlainText(m_aiThinkingDetailText);
    }
    m_aiThinkingDetail->moveCursor(QTextCursor::End);
}

void GamePage::onAIMessageReady(const QString &message, PieceColor color)
{
    // 选择对应方的聊天对话框
    QWidget *dialog = (color == PieceColor::White) ? m_aiChatDialogWhite : m_aiChatDialogBlack;
    QLabel *msgLabel = (color == PieceColor::White) ? m_aiChatMessageWhite : m_aiChatMessageBlack;
    if (!dialog || !msgLabel || message.isEmpty())
        return;

    // 设置消息内容
    msgLabel->setText(message);

    // 线性滑入并在 4 秒后隐藏；不使用 QGraphicsOpacityEffect，
    // 避免 Wayland/xcb 下的黑块以及连续消息时多个淡入淡出动画互相竞争。
    dialog->show();
    dialog->raise();
    const QPoint endPos = dialog->pos();
    auto *slide = new QPropertyAnimation(dialog, "pos", this);
    slide->setDuration(100);
    slide->setEasingCurve(QEasingCurve::Linear);
    slide->setStartValue(endPos + QPoint(0, color == PieceColor::White ? -8 : 8));
    slide->setEndValue(endPos);
    slide->start(QAbstractAnimation::DeleteWhenStopped);
    QTimer::singleShot(4000, this, [dialog]() {
        if (dialog && dialog->isVisible())
            dialog->hide();
    });
}

void GamePage::onAIRequestFailed(const QString &error)
{
    // 停止思考动画
    if (m_aiThinkingAnimTimer)
        m_aiThinkingAnimTimer->stop();
    if (m_aiThinkingPanel)
        m_aiThinkingPanel->hide();
    // AI 请求失败时不显示聊天内容
    if (m_aiChatDialogWhite)
        m_aiChatDialogWhite->hide();
    if (m_aiChatDialogBlack)
        m_aiChatDialogBlack->hide();

    m_lastAIError = error;

    // 显示失败覆盖层
    if (!m_aiErrorOverlay) {
        m_aiErrorOverlay = new QWidget(this);
        m_aiErrorOverlay->setStyleSheet(QStringLiteral(
            "QWidget { background-color: %1; border-radius: 18px; }").arg(UiTheme::kOverlayBg.name()));

        auto *layout = new QVBoxLayout(m_aiErrorOverlay);
        layout->setContentsMargins(32, 32, 32, 32);
        layout->setSpacing(14);

        m_aiErrorTitle = new QLabel(tr("AI 请求失败"), m_aiErrorOverlay);
        QFont titleFont = m_aiErrorTitle->font();
        titleFont.setPointSize(20);
        titleFont.setBold(true);
        m_aiErrorTitle->setFont(titleFont);
        m_aiErrorTitle->setAlignment(Qt::AlignCenter);
        m_aiErrorTitle->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kDanger.name()));
        layout->addWidget(m_aiErrorTitle);

        m_aiErrorLabel = new QLabel(m_aiErrorOverlay);
        m_aiErrorLabel->setTextFormat(Qt::PlainText);
        m_aiErrorLabel->setWordWrap(true);
        m_aiErrorLabel->setAlignment(Qt::AlignCenter);
        m_aiErrorLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiTheme::kMutedText.name()));
        layout->addWidget(m_aiErrorLabel);

        auto *row = new QHBoxLayout();
        row->setSpacing(12);

        m_aiErrorRetryBtn = new QPushButton(tr("重试"), m_aiErrorOverlay);
        m_aiErrorRetryBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; color: %2; border: none;"
            " border-radius: 10px; padding: 10px 24px; font-size: 14px; font-weight: bold; }"
            "QPushButton:hover { background-color: %3; }")
            .arg(UiTheme::kAccent.name()).arg(UiTheme::kTitleColor.name()).arg(QStringLiteral("#5AC85E")));
        connect(m_aiErrorRetryBtn, &QPushButton::clicked, this, &GamePage::onRetryAIClicked);
        row->addWidget(m_aiErrorRetryBtn);

        m_aiErrorCancelBtn = new QPushButton(tr("取消"), m_aiErrorOverlay);
        m_aiErrorCancelBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; color: %2; border: none;"
            " border-radius: 10px; padding: 10px 24px; font-size: 14px; font-weight: bold; }"
            "QPushButton:hover { background-color: %3; }")
            .arg(UiTheme::kCardBg.name()).arg(UiTheme::kTitleColor.name()).arg(UiTheme::kAccentSoft.name()));
        connect(m_aiErrorCancelBtn, &QPushButton::clicked, this, &GamePage::onAICancelClicked);
        row->addWidget(m_aiErrorCancelBtn);

        layout->addLayout(row);
    }

    m_aiErrorLabel->setText(error.isEmpty() ? tr("未知错误") : error);

    // 覆盖在棋盘区域中央
    const QRect boardGeo = m_board->geometry();
    const QPoint boardTopLeft = m_board->mapTo(this, QPoint(0, 0));
    m_aiErrorOverlay->setGeometry(QRect(boardTopLeft, boardGeo.size()));
    m_aiErrorOverlay->raise();
    m_aiErrorOverlay->show();
}

void GamePage::onCancelAIClicked()
{
    // 取消当前 AI 请求
    m_window->controller()->cancelAI();
}

void GamePage::onRetryAIClicked()
{
    if (m_aiErrorOverlay)
        m_aiErrorOverlay->hide();

    // 重新触发 AI 走子
    m_window->controller()->retryAI();
}

void GamePage::onAICancelClicked()
{
    if (m_aiErrorOverlay)
        m_aiErrorOverlay->hide();
}

// ---- AI vs AI 控制 ----

void GamePage::onAIVsAIStartClicked()
{
    m_window->controller()->startAIVsAI();
}

void GamePage::onAIVsAIPauseClicked()
{
    m_window->controller()->pauseAIVsAI();
}

void GamePage::onAIVsAIResumeClicked()
{
    m_window->controller()->resumeAIVsAI();
}

void GamePage::onAIVsAIStopClicked()
{
    m_window->controller()->stopAIVsAI();
}

void GamePage::onAIVsAIStateChanged(bool running, bool paused)
{
    if (!m_aiVsAiControls)
        return;

    // 根据状态启用/禁用按钮
    if (m_aiVsAiStartBtn)
        m_aiVsAiStartBtn->setEnabled(!running);
    if (m_aiVsAiPauseBtn)
        m_aiVsAiPauseBtn->setEnabled(running && !paused);
    if (m_aiVsAiResumeBtn)
        m_aiVsAiResumeBtn->setEnabled(running && paused);
    if (m_aiVsAiStopBtn)
        m_aiVsAiStopBtn->setEnabled(running);
}

// ---- 更新信息面板 ----

void GamePage::updateInfoPanel()
{
    GameController *controller = m_window->controller();
    if (!controller)
        return;

    // 当前回合：显示当前回合方，若为 AI 则显示其名称（用户填写的"名称"字段）
    if (m_turnValue) {
        const bool whiteTurn = (controller->currentTurn() == PieceColor::White);
        QString turnText = whiteTurn ? tr("白方") : tr("黑方");

        // 若当前回合方为 AI，附加其名称
        if (controller->isAIVsAI()) {
            const QString aiName = whiteTurn
                                       ? controller->whiteAIProviderName()
                                       : controller->blackAIProviderName();
            if (!aiName.isEmpty())
                turnText = QStringLiteral("%1 · %2").arg(turnText, aiName);
        } else if (whiteTurn && controller->isWhiteAI()) {
            const QString aiName = controller->whiteAIProviderName();
            if (!aiName.isEmpty())
                turnText = QStringLiteral("%1 · %2").arg(turnText, aiName);
        } else if (!whiteTurn && controller->isBlackAI()) {
            const QString aiName = controller->blackAIProviderName();
            if (!aiName.isEmpty())
                turnText = QStringLiteral("%1 · %2").arg(turnText, aiName);
        }

        m_turnValue->setText(turnText);
    }

    // 对局状态
    if (m_statusValue) {
        m_statusValue->setText(controller->statusText());
    }

    // 最近一步从历史同步（悔棋/新局/载入存档后自动清空或更新）
    if (m_lastMoveValue) {
        const MoveHistory &history = controller->history();
        if (history.isEmpty()) {
            m_lastMoveValue->setText(QString());
        } else {
            const Move &last = history.at(history.count() - 1).move;
            m_lastMoveValue->setText(QStringLiteral("%1 → %2")
                                         .arg(squareName(last.fromRow, last.fromCol))
                                         .arg(squareName(last.toRow, last.toCol)));
        }
    }
}

void GamePage::updateMovePanel()
{
    if (!m_moveList)
        return;

    GameController *controller = m_window->controller();
    if (!controller)
        return;

    m_moveList->clear();
    const MoveHistory &history = controller->history();
    for (int i = 0; i < history.count(); ++i) {
        const MoveRecord &rec = history.at(i);
        const int moveNumber = (i / 2) + 1;
        const QString prefix = (rec.move.color == PieceColor::White)
                                   ? QStringLiteral("%1. ").arg(moveNumber)
                                   : QStringLiteral("   ");
        m_moveList->addItem(prefix + rec.san);
    }
    m_moveList->scrollToBottom();
}

// ---- 结算覆盖层 ----

void GamePage::updateSettlementText(GameController::Result result, const QString &reason)
{
    QString title;
    QString subtitle;
    switch (result) {
    case GameController::Result::WhiteWin:
        title = QStringLiteral("CHECKMATE");
        subtitle = tr("白方获胜  ♔ 1-0");
        break;
    case GameController::Result::BlackWin:
        title = QStringLiteral("CHECKMATE");
        subtitle = tr("黑方获胜  ♚ 0-1");
        break;
    case GameController::Result::Draw:
        title = QStringLiteral("DRAW");
        subtitle = tr("和棋  %1").arg(GameController::resultReasonText(reason));
        break;
    default:
        return;
    }

    if (m_settlementTitle)
        m_settlementTitle->setText(title);
    if (m_settlementSubtitle)
        m_settlementSubtitle->setText(subtitle);
}

void GamePage::showSettlement(GameController::Result result, const QString &reason)
{
    if (result == GameController::Result::Ongoing)
        return;
    if (!m_settlementOverlay) {
        m_settlementOverlay = createSettlementOverlay();
        m_settlementOverlay->setParent(this);
    }
    m_lastSettlementResult = result;
    m_lastSettlementReason = reason;
    updateSettlementText(result, reason);

    // 覆盖在棋盘区域中央
    const QRect boardGeo = m_board->geometry();
    const QPoint boardTopLeft = m_board->mapTo(this, QPoint(0, 0));
    m_settlementOverlay->setGeometry(QRect(boardTopLeft, boardGeo.size()));
    m_settlementOverlay->raise();
    m_settlementOverlay->show();
    // 线性上滑出现，不使用透明度特效
    const QPoint endPos = m_settlementOverlay->pos();
    auto *slide = new QPropertyAnimation(m_settlementOverlay, "pos", this);
    slide->setDuration(120);
    slide->setEasingCurve(QEasingCurve::Linear);
    slide->setStartValue(endPos + QPoint(0, 10));
    slide->setEndValue(endPos);
    slide->start(QAbstractAnimation::DeleteWhenStopped);
}

void GamePage::hideSettlement()
{
    if (m_settlementOverlay)
        m_settlementOverlay->hide();
}

// ---- 对局保存 ----

void GamePage::saveGame(GameController::Result result, const QString &reason)
{
    GameController *controller = m_window->controller();

    // 构建对局记录
    GameRecord record;
    record.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    record.date = QDateTime::currentDateTime();
    record.mode = m_mode;
    record.opponent = m_opponent;
    record.whiteName = m_whiteName;
    record.blackName = m_blackName;
    record.moveCount = controller->history().count();
    record.reason = reason;

    // AI 对局信息
    record.whiteAIProvider = controller->whiteAIProviderName();
    record.whiteAIModel = controller->whiteAIModel();
    record.blackAIProvider = controller->blackAIProviderName();
    record.blackAIModel = controller->blackAIModel();

    // 结果文本与玩家视角结果
    const QString playerName = m_window->profile()->playerName();
    bool playerIsWhite;
    if (m_mode == GameMode::HumanVsAI) {
        // 人机对局中人类执子方明确由 AI 配置决定，不受改名/AI 名称影响
        playerIsWhite = !controller->isWhiteAI();
    } else if (m_blackName == playerName && m_whiteName != playerName) {
        playerIsWhite = false;
    } else {
        playerIsWhite = true;
    }
    switch (result) {
    case GameController::Result::WhiteWin:
        record.resultText = QStringLiteral("1-0");
        // AI vs AI 不计入玩家战绩，胜负仅作汇报（outcome 保持 Ongoing）
        record.outcome = (m_mode == GameMode::AIVsAI)
                             ? GameOutcome::Ongoing
                             : (playerIsWhite ? GameOutcome::Win : GameOutcome::Loss);
        break;
    case GameController::Result::BlackWin:
        record.resultText = QStringLiteral("0-1");
        record.outcome = (m_mode == GameMode::AIVsAI)
                             ? GameOutcome::Ongoing
                             : (playerIsWhite ? GameOutcome::Loss : GameOutcome::Win);
        break;
    case GameController::Result::Draw:
        record.resultText = QStringLiteral("½-½");
        record.outcome = GameOutcome::Draw;
        break;
    default:
        record.outcome = GameOutcome::Ongoing;
        break;
    }

    // 生成 PGN（简化：仅记录走法）
    QString pgn;
    const MoveHistory &history = controller->history();
    for (int i = 0; i < history.count(); ++i) {
        const MoveRecord &rec = history.at(i);
        if (rec.move.color == PieceColor::White)
            pgn += QStringLiteral("%1. ").arg((i / 2) + 1);
        pgn += rec.san + QStringLiteral(" ");
    }
    record.pgn = pgn.trimmed();

    // 计算 Rating 变化，随记录一起落盘；仅在写入成功后应用到玩家资料
    if (m_mode == GameMode::HumanVsHuman || m_mode == GameMode::HumanVsAI) {
        double resultScore = 0.5;
        if (record.outcome == GameOutcome::Win)
            resultScore = 1.0;
        else if (record.outcome == GameOutcome::Loss)
            resultScore = 0.0;

        const int playerRating = m_window->profile()->rating();
        const int opponentRating = 1000; // 本地对局对手 Rating 暂用默认值
        record.ratingChange = RatingSystem::ratingDelta(playerRating, opponentRating, resultScore);
    }

    if (!m_window->history()->addRecord(record)) {
        clearSavedGame();
        return;
    }
    if (record.ratingChange != 0)
        m_window->profile()->applyRatingChange(record.ratingChange);

    // 清除未完成对局存档
    clearSavedGame();
}

void GamePage::saveCurrentGame()
{
    GameController *controller = m_window->controller();

    QJsonObject obj;
    obj[QStringLiteral("mode")] = static_cast<int>(m_mode);
    obj[QStringLiteral("opponent")] = m_opponent;
    obj[QStringLiteral("whiteName")] = m_whiteName;
    obj[QStringLiteral("blackName")] = m_blackName;
    obj[QStringLiteral("fen")] = controller->state().toFen();
    obj[QStringLiteral("whiteIsAI")] = controller->isWhiteAI();
    obj[QStringLiteral("blackIsAI")] = controller->isBlackAI();
    if (controller->isWhiteAI())
        obj[QStringLiteral("whiteProviderId")] = controller->whiteAIProviderId();
    if (controller->isBlackAI())
        obj[QStringLiteral("blackProviderId")] = controller->blackAIProviderId();

    // 起始 FEN 与 UCI 走法列表，用于恢复完整棋谱与重复局面计数
    const MoveHistory &history = controller->history();
    if (!history.isEmpty())
        obj[QStringLiteral("startFen")] = history.at(0).stateBefore.toFen();
    auto promotionChar = [](PieceType type) -> QChar {
        switch (type) {
        case PieceType::Queen:  return 'q';
        case PieceType::Rook:   return 'r';
        case PieceType::Bishop: return 'b';
        case PieceType::Knight: return 'n';
        default:                return QChar();
        }
    };
    QJsonArray movesArr;
    for (int i = 0; i < history.count(); ++i) {
        const Move &m = history.at(i).move;
        QString uci = QStringLiteral("%1%2%3%4")
                          .arg(QChar('a' + m.fromCol))
                          .arg(8 - m.fromRow)
                          .arg(QChar('a' + m.toCol))
                          .arg(8 - m.toRow);
        if (m.isPromotion)
            uci += promotionChar(m.promotion);
        movesArr.append(uci);
    }
    obj[QStringLiteral("moves")] = movesArr;

    DataPaths::writeJsonAtomic(DataPaths::currentGameFile(), QJsonDocument(obj));
}

void GamePage::clearSavedGame()
{
    const QString path = DataPaths::currentGameFile();
    if (QFile::exists(path))
        QFile::remove(path);
}
