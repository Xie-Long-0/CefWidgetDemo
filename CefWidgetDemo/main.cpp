#include "CefWidgetDemo.h"
#include <QtWidgets/QApplication>
#include <QTimer>
#include <QThread>
#include <QDir>
#include <QDate>
#include <QTranslator>
#include <windows.h>
#include "MyCefApp.h"

int main(int argc, char *argv[])
{
    SetConsoleOutputCP(65001);

    // CEF初始化
    CefEnableHighDPISupport();
    const HINSTANCE h_instance = static_cast<HINSTANCE>(GetModuleHandle(nullptr));
    CefMainArgs main_args(h_instance);
    CefRefPtr<MyCefApp> cef_app(new MyCefApp);

    int exit_code = CefExecuteProcess(main_args, cef_app, nullptr);
    if (exit_code != -1)
    {
        return exit_code;
    }

    CefSettings csetting;
    csetting.no_sandbox = true;
    csetting.multi_threaded_message_loop = true;
    csetting.windowless_rendering_enabled = true;
    // 设置日志等级（如 LOGSEVERITY_DEBUG 可记录最详细信息）
    csetting.log_severity = LOGSEVERITY_INFO;
    // 指定日志文件的绝对保存路径
    QDir dir = QDir::current();
    if (dir.mkpath("log/cef"))
    {
        dir.cd("log/cef");
        QString cefLogFile = dir.absolutePath() + QDate::currentDate().toString("'/console'_yyyyMMdd'.log'");
        CefString(&csetting.log_file).FromString(cefLogFile.toStdString());
    }
    CefString(&csetting.locale) = "zh_CN";

    if (!CefInitialize(main_args, csetting, cef_app, nullptr))
    {
        qCritical() << "Failed to initialize CEF";
        CefShutdown();
        return -2;
    }

    QApplication app(argc, argv);

    QLocale locale = QLocale(QLocale::Chinese, QLocale::China);
    QLocale::setDefault(locale);
    // 加载Qt自带的翻译
    QTranslator translator_qt;
    if (translator_qt.load(locale, "qt", "_", "translations/"))
    {
        qApp->installTranslator(&translator_qt);
    }
    else
    {
        qWarning() << "Load Qt translation failed";
    }

    auto w = new CefWidgetDemo;
    w->show();

    exit_code = app.exec();
    w->deleteLater();

    int i = 10;
    while (!cef_app->isCanQuit() && --i != 0)
    {
        app.processEvents();
        QThread::msleep(1);
        qDebug("Do clean CEF loopwork");
    }

    CefShutdown();
    qDebug("------Cef Quit------");
    return exit_code;
}
