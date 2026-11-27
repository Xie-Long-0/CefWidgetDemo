#pragma once

#include <QObject>
#include <QDebug>
#include <QMutex>
#include <QMutexLocker>
#include <include/cef_app.h>

class MyCefApp : public CefApp, public CefRenderProcessHandler, public CefV8Handler
{
public:
    static MyCefApp* Instance()
    {
        static MyCefApp inst;
        return &inst;
    }

	CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override {
		return this;
	}

    void OnBeforeCommandLineProcessing(const CefString &process_type, CefRefPtr<CefCommandLine> command_line) override;

    void OnContextCreated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context) override;

    bool Execute(const CefString & name, CefRefPtr<CefV8Value> object, const CefV8ValueList & arguments, CefRefPtr<CefV8Value>&retval, CefString & exception) override;

    void OnFocusedNodeChanged(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefDOMNode> node) override;

    bool isCanQuit() const
    {
        return (m_clientCount <= 0);
    }

    void onBrowserChanged(int delta)
    {
        QMutexLocker ml(&m_mutex);
        m_clientCount += delta;
    }

private:
	IMPLEMENT_REFCOUNTING(MyCefApp);

    virtual ~MyCefApp()
    {
        qDebug("CefApp exit");
    }

    QMutex m_mutex;
    int m_clientCount = 0;
    bool last_node_is_editable_ = false;
};
