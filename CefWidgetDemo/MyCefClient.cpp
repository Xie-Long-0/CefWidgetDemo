#include "MyCefClient.h"
#include <QJsonParseError>
#include <QDebug>
#include <QSize>
#include <QStandardPaths>
#include <QFileInfo>
#include <QDesktopServices>
#include <QJsonObject>
#include <QJsonValue>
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


void MyCefClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
{
    qDebug("Browser created: %d", browser->GetIdentifier());
    if (m_browser)
        return;
    m_browser = browser;
    MyCefApp::Instance()->onBrowserChanged(1);
    emit browserCreated();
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
        emit loadFinished(true);
    }
}

void MyCefClient::OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, TransitionType transition_type)
{
    qDebug() << "\033[32mLoadStart:" << frame->GetURL().ToString().c_str() << QString::number(transition_type, 16) << "\033[0m";
}

void MyCefClient::OnLoadEnd(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int httpStatusCode)
{
    qDebug() << "\033[32mLoadEnd:" << frame->GetURL().ToString().c_str() << httpStatusCode << "\033[0m";
}

void MyCefClient::OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode errorCode, const CefString &errorText, const CefString &failedUrl)
{
    qDebug() << "\033[31mLoadError:" << failedUrl.ToString().c_str() << errorText.ToString().c_str() << "\033[0m";
    emit loadFinished(false);
}

bool MyCefClient::OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request, bool user_gesture, bool is_redirect)
{
    //LOG2_I("BrowseRequest: %s", request->GetURL().ToString().c_str());
    //qDebug("\033[33mBrowseRequest: %s\033[0m", request->GetURL().ToString().c_str());
    // true取消导航，false继续
    return false;
}

void MyCefClient::OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString &url)
{
    QString qUrl = url.ToString().c_str();
    qDebug("\033[36mOnAddressChange: %s\033[0m", url.ToString().c_str());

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

/**
 * @brief 解析JS消息，约定消息格式为：{"method": "js_method_name", "params": {...}, "id": 123}
 */
bool MyCefClient::parseJsMsg(const QByteArray &bytes, QString &method, QJsonValue &params, int &id)
{
    QJsonParseError json_error;
    QJsonDocument doc = QJsonDocument::fromJson(bytes, &json_error);
    if (json_error.error != QJsonParseError::NoError)
    {
        qCritical() << "ParseError:" << json_error.errorString();
        qCritical().noquote() << "Data:" << bytes;
        return false;
    }

    QJsonObject obj = doc.object();
    QJsonValue value;
    bool bRet = false;
    do
    {
        value = obj.value("method");
        if (!value.isString())
            break;
        method = value.toString();

        params = obj.value("params");

        value = obj.value("id");
        if (!value.isDouble())
            break;
        id = value.toInt();

        bRet = true;
    } while (0);

    return bRet;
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
            qDebug("JS → C++: %s %s", message_name.c_str(), data_from_js.c_str());

            QByteArray bytes = QByteArray::fromStdString(data_from_js);
            QString method;
            QJsonValue params;
            int id = 0;
            bool ret = parseJsMsg(bytes, method, params, id);
            if (!ret)
            {
                return false;
            }

            if (method.startsWith("js_"))
            {
                emit sigJsCommonMsg(method, params);
            }
            else
            {
                qDebug("method[%s] not suppoerted!", method.toStdString().c_str());
            }
		}
		return true;
	}
	return false;
}

// 发送消息到JS
void MyCefClient::SendMessageToJS(const QString &method, const QJsonValue &param)
{
	if (m_browser)
	{
        // 构造消息
        static int id = 1;
        QJsonObject messageObj;
        messageObj["method"] = method;
        messageObj["params"] = param;
        messageObj["id"] = id++;
        QJsonDocument doc(messageObj);
        QByteArray message = doc.toJson(QJsonDocument::Compact);

		// 直接执行JavaScript代码
		std::string js = "if (window.receiveFromCpp) window.receiveFromCpp('" + message.toStdString() + "')";
		m_browser->GetMainFrame()->ExecuteJavaScript(js, m_browser->GetMainFrame()->GetURL(), 0);

		qDebug().noquote() << "C++ → JS:" << message;
	}
}
