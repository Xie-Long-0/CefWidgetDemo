#pragma once

#include <QObject>
#include <QDebug>
#include <QMutex>
#include <QMutexLocker>
#include <include/cef_app.h>

class MyCefApp : public CefApp, public CefRenderProcessHandler, public CefV8Handler
{
public:
    static MyCefApp* Instance() {
        static MyCefApp inst;
        return &inst;
    }

	CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override {
		return this;
	}

    void OnBeforeCommandLineProcessing(const CefString& process_type, CefRefPtr<CefCommandLine> command_line) override
    {
        command_line->AppendSwitch("disable-web-security");
        command_line->AppendSwitch("allow-file-access-from-files");
        command_line->AppendSwitch("allow-cross-origin-auth-prompt");
        command_line->AppendSwitch("allow-running-insecure-content");
        command_line->AppendSwitch("enable-media-stream");
        command_line->AppendSwitch("use-fake-ui-for-media-stream");
    }

	void OnContextCreated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context) override
	{
		CefRefPtr<CefV8Value> global = context->GetGlobal();
		CefRefPtr<CefV8Value> func = CefV8Value::CreateFunction("sendMessageToCpp", this);
		global->SetValue("sendMessageToCpp", func, V8_PROPERTY_ATTRIBUTE_NONE);
	}

	bool Execute(const CefString& name, CefRefPtr<CefV8Value> object, const CefV8ValueList& arguments, CefRefPtr<CefV8Value>& retval, CefString& exception) override
    {
        if (name == "sendMessageToCpp" && arguments.size() > 0 && arguments[0]->IsString())
        {
            CefRefPtr<CefBrowser> browser = CefV8Context::GetCurrentContext()->GetBrowser();
            CefRefPtr<CefProcessMessage> msg = CefProcessMessage::Create("msg_js_to_cpp");
            msg->GetArgumentList()->SetString(0, arguments[0]->GetStringValue());
            browser->GetMainFrame()->SendProcessMessage(PID_BROWSER, msg);

            return true;
        }
        return false;
    }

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
};
