#pragma once
#include "include/cef_render_handler.h"
#include <QMetaObject>
#include <QApplication>
#include <QEventLoop>
#include <QThread>
#include <QImage>
#include <QMutex>

class MyCefView;

class MyCefRenderHandler : public CefRenderHandler
{
    IMPLEMENT_REFCOUNTING(MyCefRenderHandler);

public:
    MyCefRenderHandler(MyCefView *widget);

    void OnPaint(CefRefPtr<CefBrowser> browser, PaintElementType type, const RectList &dirtyRects,
        const void *buffer, int width, int height) override;
    void GetViewRect(CefRefPtr<CefBrowser> browser, CefRect &rect) override;
    bool GetScreenPoint(CefRefPtr<CefBrowser> browser,
        int viewX, int viewY, int &screenX, int &screenY) override;
    bool GetScreenInfo(CefRefPtr<CefBrowser> browser, CefScreenInfo &screen_info) override;
    void OnPopupShow(CefRefPtr<CefBrowser> browser, bool show) override;
    void OnPopupSize(CefRefPtr<CefBrowser> browser, const CefRect &rect) override;
    void OnImeCompositionRangeChanged(CefRefPtr<CefBrowser> browser, const CefRange &selected_range, const RectList &character_bounds) override;
    void OnVirtualKeyboardRequested(CefRefPtr<CefBrowser> browser, TextInputMode input_mode) override;
    void render();

    void updatePopupVisibility(bool visible)
    {
        m_showPopup = visible;
        if (!visible)
        {
            // clear popup image when hide popup
            QMutexLocker locker(&m_cefPopupLock);
            m_cefPopupImage = QImage();
            m_popupRect = CefRect();
        }
    }

    void updatePopupRect(const CefRect &rect)
    {
        m_popupRect = rect;
    }

private:
    MyCefView *m_widget = nullptr;
    QImage m_cefViewImage;
    QImage m_cefPopupImage;
    QMutex m_cefViewLock;
    QMutex m_cefPopupLock;
    // popup status
    CefRect m_popupRect;
    bool m_showPopup = false;
};
