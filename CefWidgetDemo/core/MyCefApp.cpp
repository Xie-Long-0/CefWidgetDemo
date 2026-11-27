#include "MyCefApp.h"

void MyCefApp::OnBeforeCommandLineProcessing(const CefString &process_type, CefRefPtr<CefCommandLine> command_line)
{
    //command_line->AppendSwitch("disable-web-security");
    command_line->AppendSwitch("allow-file-access-from-files");
    //command_line->AppendSwitch("allow-cross-origin-auth-prompt");
    command_line->AppendSwitch("allow-running-insecure-content");
    command_line->AppendSwitch("enable-media-stream");
    command_line->AppendSwitch("use-fake-ui-for-media-stream");
    // 如 GPU 进程每次启动都初始化失败，可开启 --disable-gpu
    command_line->AppendSwitch("disable-gpu");
}

void MyCefApp::OnContextCreated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context)
{
    // 注册一个函数给 JS 调用
    CefRefPtr<CefV8Value> global = context->GetGlobal();
    CefRefPtr<CefV8Value> func = CefV8Value::CreateFunction("sendMessageToCpp", this);
    global->SetValue("sendMessageToCpp", func, V8_PROPERTY_ATTRIBUTE_NONE);
}

bool MyCefApp::Execute(const CefString &name, CefRefPtr<CefV8Value> object, const CefV8ValueList &arguments, CefRefPtr<CefV8Value> &retval, CefString &exception)
{
    // 接收 JS 调用 sendMessageToCpp 函数的参数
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

void MyCefApp::OnFocusedNodeChanged(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefDOMNode> node)
{
    bool is_editable = (node.get() && node->IsEditable());
    if (is_editable != last_node_is_editable_)
    {
        // Notify the browser of the change in focused element type.
        last_node_is_editable_ = is_editable;
        CefRefPtr<CefProcessMessage> message = CefProcessMessage::Create("CefViewClientRender.FocusedNodeChanged");
        message->GetArgumentList()->SetBool(0, is_editable);
        frame->SendProcessMessage(PID_BROWSER, message);
    }
}
