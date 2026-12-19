#pragma once

#include <QObject>
#include <QUrl>
#include <QMap>

#include "include/cef_client.h"
#include "include/cef_browser.h"
#include "include/cef_callback.h"
#include "include/cef_devtools_message_observer.h"
#include "MyCefRenderHandler.h"

namespace MyCef {
enum ClientID
{
    General,
    ClientID_Max
};
};

class MyDevToolsObserver : public CefDevToolsMessageObserver
{
    IMPLEMENT_REFCOUNTING(MyDevToolsObserver);
public:
    void OnDevToolsMethodResult(CefRefPtr<CefBrowser> browser, int message_id, bool success, const void *result, size_t result_size) override;
};

class MyCefClient : public QObject
    , public CefClient
    , public CefLifeSpanHandler   // 浏览器生命周期管理
    , public CefLoadHandler       // 处理页面加载事件
    , public CefRequestHandler    // 导航请求拦截
    , public CefResourceRequestHandler // 资源请求拦截
    , public CefDisplayHandler
    , public CefDownloadHandler
{
    Q_OBJECT
    IMPLEMENT_REFCOUNTING(MyCefClient);

public:
    MyCefClient(MyCef::ClientID id, CefRefPtr<MyCefRenderHandler> renderHandler)
        : m_id(id)
        , m_renderHandler(renderHandler)
    {
        qRegisterMetaType<MyCef::ClientID>("MyCef::ClientID");
    }
    ~MyCefClient()
    {
        qDebug("MyCefClient Destroyed");
    }

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override
    {
        return this;
    }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override
    {
        return this;
    }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override
    {
        return this;
    }
    CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request, bool is_navigation, bool is_download, const CefString &request_initiator, bool &disable_default_handling) override
    {
        return this;
    }
    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override
    {
        return m_renderHandler;
    }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override
    {
        return this;
    }
    CefRefPtr<CefDownloadHandler> GetDownloadHandler() override
    {
        return this;
    }
    CefRefPtr<CefRenderHandler> GetRenderHandler() override
    {
        return m_renderHandler;
    }
    CefRefPtr<CefFocusHandler> GetFocusHandler() override
    {
        return m_renderHandler;
    }

    // CefLifeSpanHandler methods:
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;
    // 拦截新窗口
    bool OnBeforePopup(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString &target_url,
        const CefString &target_frame_name, CefLifeSpanHandler::WindowOpenDisposition target_disposition,
        bool user_gesture, const CefPopupFeatures &popupFeatures, CefWindowInfo &windowInfo,
        CefRefPtr<CefClient> &client, CefBrowserSettings &settings, CefRefPtr<CefDictionaryValue> &extra_info, bool *no_javascript_access) override
    {
        // 直接在当前浏览器加载新 URL
        //browser->GetMainFrame()->LoadURL(target_url);
        emit popupWindowOpen(QString(target_url.ToString().c_str()));
        //返回 true 表示阻止 CEF 创建新窗口
        return true;
    }

    // CefLoadHandler methods:
    void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool isLoading, bool canGoBack, bool canGoForward) override;
    void OnLoadStart(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, TransitionType transition_type) override;
    void OnLoadEnd(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int httpStatusCode) override;
    void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, ErrorCode errorCode,
                     const CefString &errorText, const CefString &failedUrl) override;

    // CefRequestHandler methods:
    // Frame导航开始前
    bool OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request, bool user_gesture, bool is_redirect) override;

    void OnAddressChange(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, const CefString &url) override;

    // CefResourceRequestHandler methods:
    // 拦截资源加载请求
    cef_return_value_t OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefRequest> request, CefRefPtr<CefCallback> callback) override;

    // 拦截下载请求
    void OnBeforeDownload(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDownloadItem> download_item, const CefString &suggested_name, CefRefPtr<CefBeforeDownloadCallback> callback) override;
    void OnDownloadUpdated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefDownloadItem> download_item, CefRefPtr<CefDownloadItemCallback> callback) override;

    CefRefPtr<CefBrowser> getBrowser() const
    {
        return m_browser;
    }

    QString getLastUrl() const
    {
        return m_lastUrl;
    }

    void closeBrowser();

    void setLoadUrl(const QString &url, const QMap<QByteArray, QByteArray> &headers = {})
    {
        m_url = url;
        m_headers = headers;
    }

    //JS消息接收处理
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefProcessId source_process, CefRefPtr<CefProcessMessage> message) override;

    //JS消息发送接口
    void SendMessageToJS(const QByteArray &message);

public slots:
    void reload();
    void getPageSource();

signals:
    void browserCreated();
    void browserClosed();
    void loadFinished(bool ok);
    void sigJsCommonMsg(const QByteArray &message);
    void popupWindowOpen(const QString &url);
    void addressChanged(const QString &url);
    void sigFocusedNodeChanged(bool is_editable);

private:
    CefRefPtr<CefBrowser> m_browser;
    CefRefPtr<MyCefRenderHandler> m_renderHandler;
    CefRefPtr<CefRegistration> m_devtoolsRegistration;
    CefRefPtr<MyDevToolsObserver> m_devtoolsObserver;
    QString m_url;
    QString m_lastUrl;
    QMap<QByteArray, QByteArray> m_headers;
    MyCef::ClientID m_id = MyCef::General;
};
