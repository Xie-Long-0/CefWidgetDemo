#pragma once

#include <QWidget>
#include <QMenu>
#include <QImage>
#include <QTouchEvent>

#include "MyCefClient.h"
#include "MyCefRenderHandler.h"
#include "MyCefMenuBuilder.h"

class MyCefView : public QWidget
{
    Q_OBJECT

private:
    struct OsrPrivateData
    {
        // allowed drag operations
        int32_t allowedDragOperations_;

        // IME parameters
        QRect imeCursorRect_;

        /// <summary>
        /// workaround for:
        /// https://github.com/chromiumembedded/cef/issues/3870
        /// after navigation CEF resets the browser focus status
        /// without any callback notification (AKA, released the
        /// focus silently), so we need to keep the CEF browser
        /// focus status by ourself, and at every loadEnd callback
        /// we need to sync the status to CEF browser.
        /// </summary>
        bool hasCefGotFocus_ = false;

        // context menu status and parameters
        bool isShowingContextMenu_ = false;
        QMenu *contextMenu_ = nullptr;
        CefRefPtr<CefRunContextMenuCallback> contextMenuCallback_;
    } osr;

public:
    MyCefView(MyCef::ClientID id, QWidget *parent = nullptr);
    ~MyCefView();

    QString getLastUrl() const
    {
        if (m_client)
            return m_client->getLastUrl();
        return QString();
    }

public slots:
    void init();
    void uninit();
    void loadUrl(const QString &url, const QMap<QByteArray, QByteArray> &headers = {});
    void reloadPage();

    void onOsrImeCursorRectChanged(const QRect &rect);
    void onStartDragging(CefRefPtr<CefDragData> &dragData, CefRenderHandler::DragOperationsMask allowedOps);
    void onUpdateDragCursor(CefRenderHandler::DragOperationsMask allowedOps);
    void onBeforeCefContextMenu(const MenuBuilder::MenuData &data);
    void onRunCefContextMenu(const QPoint &pos, CefRefPtr<CefRunContextMenuCallback> callback);
    void onCefContextMenuDismissed();
    void onCefWindowLostTabFocus(bool next);
    void onCefWindowGotFocus();

    void GetPageSource();

    // 发送JS消息
    void sendMessageToJS(const QString &method, const QJsonValue &param);

private slots:
    void onReceiveJsCommonMsg(const QByteArray &message);

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    bool event(QEvent *e) override;

private:
    void onViewInputMethodEvent(QInputMethodEvent *e);
    void onViewKeyEvent(QKeyEvent *e);
    void onViewMouseEvent(QMouseEvent *e);
    void onTouchEvent(QTouchEvent *e);
    void onDragEnterEvent(QDragEnterEvent *e);
    void onDragMoveEvent(QDragMoveEvent *e);
    void onDragLeaveEvent(QDragLeaveEvent *e);
    void onDropEvent(QDropEvent *e);
    void onContextMenuEvent(QContextMenuEvent *e);
    void onContextMenuTriggered(QAction *act);
    void onContextMenuDestroyed(QObject *);
    void onCefInputStateChanged(bool editable);

    /**
     * @brief 解析JS消息，约定消息格式为：{"method": "js_method_name", "params": {...}, "id": 123}
     */
    bool parseJsMsg(const QByteArray &bytes, QString &method, QJsonValue &params, int &id);

signals:
    void browserCreated();
    void browserClosed();
    void loadFinished(bool ok);
    void sigJsCommonMsg(const QString &method, const QJsonValue &params);
    void popupWindowOpen(const QString &url);
    void addressChanged(const QString &url);

private:
    CefRefPtr<MyCefClient> m_client;
    CefRefPtr<MyCefRenderHandler> m_renderHandler;
    MyCef::ClientID m_id;
};
