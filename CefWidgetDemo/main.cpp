#include "CefWidgetDemo.h"
#include <QtWidgets/QApplication>
#include <QTimer>
#include <QThread>
#include <windows.h>
#include "MyCefApp.h"

int main(int argc, char *argv[])
{
    SetConsoleOutputCP(65001);

    // CEF初始化
    //CefEnableHighDPISupport();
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
    csetting.multi_threaded_message_loop = false;
    csetting.windowless_rendering_enabled = true;

    if (!CefInitialize(main_args, csetting, cef_app, nullptr))
    {
        return -2;
    }

    QApplication app(argc, argv);
    auto w = new CefWidgetDemo;
    w->show();

    // 定时调用CEF消息队列
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, []() {
        CefDoMessageLoopWork();
        });
    timer.start(10);

    qApp->processEvents();

    exit_code = app.exec();
    timer.stop();

    do
    {
        for (int i = 10; i > 0; --i)
        {
            CefDoMessageLoopWork();
            app.processEvents();
            QThread::msleep(10);
        }
    } while (!cef_app->isCanQuit());

    CefShutdown();
    qDebug("------Cef Quit------");
    return exit_code;
}
