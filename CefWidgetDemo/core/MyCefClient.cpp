#include "MyCefClient.h"
#include <QDebug>
#include <QSize>
#include <QStandardPaths>
#include <QFileInfo>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QFileDialog>
#include <QDateTime>
#include <QSysInfo>
#include "include/wrapper/cef_helpers.h"
#include "MyCefApp.h"

#include "include/cef_task.h"

class MyCefCloseBrowserTask : public CefTask
{
public:
    explicit MyCefCloseBrowserTask(CefRefPtr<CefBrowser> browser)
        : browser_(browser)
    {
    }

    void Execute() override
    {
        if (browser_ && browser_->GetHost())
        {
            browser_->GetHost()->CloseBrowser(true);
        }
    }
private:
    CefRefPtr<CefBrowser> browser_;
    IMPLEMENT_REFCOUNTING(MyCefCloseBrowserTask);
};

static int g_msgId = 10000;

namespace {

void replyToJs(MyCefClient *client, const QJsonValue &id, const QJsonObject &result, const QString &error = QString())
{
    QJsonObject response;
    response["method"] = "cpp_response";
    response["id"] = id;
    if (error.isEmpty())
        response["result"] = result;
    else
        response["error"] = error;
    client->SendMessageToJS(QJsonDocument(response).toJson(QJsonDocument::Compact));
}

void pushToJs(MyCefClient *client, const QString &text)
{
    QJsonObject params;
    params["text"] = text;
    QJsonObject push;
    push["method"] = "cpp_push";
    push["params"] = params;
    client->SendMessageToJS(QJsonDocument(push).toJson(QJsonDocument::Compact));
}

void answerJsDemoRequest(MyCefClient *client, const QByteArray &bytes)
{
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return;

    QJsonObject request = doc.object();
    const QString method = request.value("method").toString();
    const QJsonObject params = request.value("params").toObject();
    const QJsonValue id = request.value("id");

    QJsonObject result;
    QString error;

    if (method == "js_echo")
    {
        const QString text = params.value("text").toString();
        result["text"] = text;
        result["length"] = text.toUtf8().size();
    }
    else if (method == "js_getTime")
    {
        result["iso"] = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
        result["timestampMs"] = QDateTime::currentMSecsSinceEpoch();
    }
    else if (method == "js_calculate")
    {
        const QJsonValue aValue = params.value("a");
        const QJsonValue bValue = params.value("b");
        const QString op = params.value("op").toString();
        if (!aValue.isDouble() || !bValue.isDouble())
        {
            error = "参数 a、b 必须是数字";
        }
        else
        {
            const double a = aValue.toDouble();
            const double b = bValue.toDouble();
            if (op == "+")
                result["value"] = a + b;
            else if (op == "-")
                result["value"] = a - b;
            else if (op == "*")
                result["value"] = a * b;
            else if (op == "/")
            {
                if (b == 0)
                    error = "除数不能为 0";
                else
                    result["value"] = a / b;
            }
            else
                error = "不支持的运算符: " + op;
        }
    }
    else if (method == "js_getSystemInfo")
    {
        result["product"] = QSysInfo::prettyProductName();
        result["architecture"] = QSysInfo::currentCpuArchitecture();
        result["qtVersion"] = QString(QT_VERSION_STR);
    }
    else if (method == "js_requestPush")
    {
        pushToJs(client, "这是一条由 C++ 主动推送的消息（" + QDateTime::currentDateTime().toString("HH:mm:ss") + "）");
        result["ok"] = true;
    }
    else
    {
        return; // 其他业务方法留给 Qt 上层通过 sigJsCommonMsg 处理
    }

    replyToJs(client, id, result, error);
}

} // namespace

void MyDevToolsObserver::OnDevToolsMethodResult(CefRefPtr<CefBrowser> browser, int message_id, bool success, const void *result, size_t result_size)
{
    if (message_id != g_msgId || !success)
        return;

    QByteArray json(static_cast<const char *>(result), result_size);
    QJsonObject obj = QJsonDocument::fromJson(json).object();
    QJsonValue value = obj.value("data");

    QString fileName = QString("/page_%1.mhtml").arg(g_msgId);
    QString filePath = QFileDialog::getSaveFileName(nullptr, "保存文件", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + fileName,
        "MHTML files (*.mhtml);;All Files (*.*)");
    if (filePath.isEmpty())
        return;
    QFile file(filePath);
    file.open(QIODevice::WriteOnly | QIODevice::Truncate);
    file.write(value.toString().toUtf8());

    file.close();
}


void MyCefClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
{
    qDebug("Browser created: %d", browser->GetIdentifier());
    if (m_browser)
        return;
    m_browser = browser;
    MyCefApp::Instance()->onBrowserChanged(1);
    emit browserCreated();

    m_devtoolsObserver = new MyDevToolsObserver();
    m_devtoolsRegistration = browser->GetHost()->AddDevToolsMessageObserver(m_devtoolsObserver);
}

void MyCefClient::OnBeforeClose(CefRefPtr<CefBrowser> browser)
{
    qDebug("Browser closed: %d", browser->GetIdentifier());
    if (!m_browser->IsSame(browser))
        return;
    MyCefApp::Instance()->onBrowserChanged(-1);
    emit browserClosed();
}

void MyCefClient::OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool isLoading, bool canGoBack, bool canGoForward)
{
    if (!isLoading)
    {
        qDebug() << "LoadingState: isLoading=" << isLoading << ", canGoBack=" << canGoBack << ", canGoForward=" << canGoForward;
        emit loadFinished(true);
    }
}

void MyCefClient::OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, TransitionType transition_type)
{
    qDebug() << "LoadStart:" << frame->GetURL().ToString().c_str() << QString::number(transition_type, 16);
}

void MyCefClient::OnLoadEnd(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int httpStatusCode)
{
    qDebug("LoadEnd: %s httpstatus: %d", frame->GetURL().ToString().c_str(), httpStatusCode);

    // 示例：交互演示页加载完成后，C++ 主动推送一条欢迎消息
    if (frame->IsMain() && frame->GetURL().ToString().find("interaction_demo.html") != std::string::npos)
    {
        pushToJs(this, "C++ 内核已就绪，可以开始交互了。");
    }
}

void MyCefClient::OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode errorCode, const CefString &errorText, const CefString &failedUrl)
{
    qWarning("LoadError: %s, %s", failedUrl.ToString().c_str(), errorText.ToString().c_str());
    emit loadFinished(false);
}

bool MyCefClient::OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request, bool user_gesture, bool is_redirect)
{
    qDebug("BrowseRequest: %s", request->GetURL().ToString().c_str());
    // true取消导航，false继续
    return false;
}

void MyCefClient::OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString &url)
{
    QString qUrl = url.ToString().c_str();
    qDebug("OnAddressChange: %s", url.ToString().c_str());
    emit addressChanged(qUrl);
    m_lastUrl = qUrl;
}

cef_return_value_t MyCefClient::OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request, CefRefPtr<CefRequestCallback> callback)
{
    CefRequest::HeaderMap headers;
    request->GetHeaderMap(headers);
    for (auto &key : m_headers.keys())
    {
        headers.insert({ key.toStdString(), m_headers[key].toStdString() });
    }
    headers.insert({ "Access-Control-Allow-Origin", "*" });
    headers.insert({ "Access-Control-Allow-Headers", "*" });
    request->SetHeaderMap(headers);
    return RV_CONTINUE;
}

void MyCefClient::OnBeforeDownload(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDownloadItem> download_item, const CefString &suggested_name, CefRefPtr<CefBeforeDownloadCallback> callback)
{
    static bool first = true;
    QString savePath;
    if (first)
    {
        first = false;
        savePath = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + '/';
    }
    savePath.append(suggested_name.ToString().c_str());
    savePath.replace('/', '\\');
    qDebug() << "Download path:" << savePath;
    callback->Continue(savePath.toStdString(), true);
}

void MyCefClient::OnDownloadUpdated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDownloadItem> download_item, CefRefPtr<CefDownloadItemCallback> callback)
{
    if (download_item->IsComplete())
    {
        //打开文件路径
        QString filePath = QString::fromStdString(download_item->GetFullPath().ToString());
        QFileInfo fileInfo(filePath);
        QDesktopServices::openUrl(fileInfo.absolutePath());
    }
}

void MyCefClient::reload()
{
    if (m_browser)
    {
        m_browser->GetMainFrame()->LoadURL(m_url.toStdString());
    }
}

void MyCefClient::getPageSource()
{
    if (m_browser)
    {
        auto params = CefDictionaryValue::Create();

        params->SetString("format", "mhtml");

        m_browser->GetHost()->ExecuteDevToolsMethod(
            ++g_msgId,
            "Page.captureSnapshot",
            params);
    }
}

void MyCefClient::closeBrowser()
{
    // 获取 UI 线程的 task runner 并 post
    CefRefPtr<CefTaskRunner> runner = CefTaskRunner::GetForThread(TID_UI);
    if (runner && runner->BelongsToCurrentThread())
    {
        // 已经在 UI 线程
        if (m_browser && m_browser->GetHost())
            m_browser->GetHost()->CloseBrowser(true);
    }
    else if (runner)
    {
        runner->PostTask(new MyCefCloseBrowserTask(m_browser));
    }
}

// 处理来自JS的消息
bool MyCefClient::OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefProcessId source_process, CefRefPtr<CefProcessMessage> message)
{
    const std::string message_name = message->GetName();
    CefRefPtr<CefListValue> args = message->GetArgumentList();

    if (message_name == "msg_js_to_cpp")
    {
        if (args->GetSize() > 0)
        {
            std::string data_from_js = args->GetString(0).ToString();
            qDebug("JS -> C++: %s %s", message_name.c_str(), data_from_js.c_str());

            QByteArray bytes = QByteArray::fromStdString(data_from_js);
            // 保留既有通道，业务层可通过 MyCefView::sigJsCommonMsg 自行接管
            emit sigJsCommonMsg(bytes);
            // 演示：解析统一协议并直接回应
            answerJsDemoRequest(this, bytes);
        }
        return true;
    }
    return false;
}

// 发送消息到JS
void MyCefClient::SendMessageToJS(const QByteArray &message)
{
    if (!m_browser || !m_browser->GetMainFrame())
        return;

    // 将内容包装进 JSON 对象字面量，避免引号、换行等字符破坏脚本
    QJsonObject wrapper;
    wrapper["payload"] = QString::fromUtf8(message);
    const std::string jsonLiteral = QJsonDocument(wrapper).toJson(QJsonDocument::Compact).toStdString();
    const std::string js =
        "if (typeof window.receiveFromCpp === 'function') {"
        "window.receiveFromCpp((" + jsonLiteral + ").payload);}";

    m_browser->GetMainFrame()->ExecuteJavaScript(js, m_browser->GetMainFrame()->GetURL(), 0);

    qDebug().noquote() << "C++ -> JS:" << message;
}
