#pragma once

#include <QWidget>
#include <QMenu>
#include <QImage>

#include "MyCefClient.h"
#include "MyCefRenderHandler.h"

class MyCefView : public QWidget
{
    Q_OBJECT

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
    MyCefView(QWidget *parent = nullptr);
    ~MyCefView();

    void onLoadUrl(const QString &url);
    void uninit();
    void setAutoLoad(bool autoLoad)
    {
        m_autoLoad = autoLoad;
    }

public slots:
    void init();
    void updateImage(const QImage &image)
    {
        m_image = image;
        update();
    }

    void onOsrImeCursorRectChanged(const QRect &rect);

signals:
    void popupWindowOpen(const QString &url);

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

private:
    CefRefPtr<MyCefClient> m_client;
    CefRefPtr<MyCefRenderHandler> m_renderHandler;
    QImage m_image;
    bool m_autoLoad = false;
};
