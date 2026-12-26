#include <QApplication>
#include <QComboBox>
#include <QEvent>

#include "MainWindow.h"
#include "UiTheme.h"

namespace {

// 阻止鼠标滚轮误改下拉框选项（页面与列表滚动不受影响）
class ComboWheelFilter : public QObject
{
public:
    explicit ComboWheelFilter(QObject *parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::Wheel && qobject_cast<QComboBox *>(obj))
            return true;
        return QObject::eventFilter(obj, event);
    }
};

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Weqi"));
    app.setApplicationDisplayName(QStringLiteral("Weqi"));
    app.setOrganizationName(QStringLiteral("Weqi"));

    // 统一应用级深色板：QComboBox 弹出容器等顶级弹窗不继承主窗口调色板，
    // 否则会沿用 Qt 默认浅灰 #efefef，在下拉菜单上下露出白边。
    QPalette pal = app.palette();
    pal.setColor(QPalette::Window, UiTheme::kPanelBg);
    pal.setColor(QPalette::Base, UiTheme::kPanelBg);
    pal.setColor(QPalette::WindowText, UiTheme::kTitleColor);
    pal.setColor(QPalette::Text, UiTheme::kTitleColor);
    pal.setColor(QPalette::ButtonText, UiTheme::kTitleColor);
    pal.setColor(QPalette::Highlight, UiTheme::kAccent);
    pal.setColor(QPalette::HighlightedText, UiTheme::kTitleColor);
    app.setPalette(pal);
    app.installEventFilter(new ComboWheelFilter(&app));

    MainWindow window;
    // DSH 插件可带 --bridge 启动 Weqi 并自动开启本机控制桥
    bool bridgeFlag = false;
    quint16 bridgePort = 31811;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--bridge")) {
            bridgeFlag = true;
        } else if (arg.startsWith(QStringLiteral("--bridge-port="))) {
            bool ok = false;
            const int p = arg.mid(QStringLiteral("--bridge-port=").size()).toInt(&ok);
            if (ok && p > 0 && p <= 65535) {
                bridgePort = static_cast<quint16>(p);
                bridgeFlag = true;
            }
        }
    }
    if (bridgeFlag)
        window.setBridgeForced(true, bridgePort);
    window.show();

    return app.exec();
}
