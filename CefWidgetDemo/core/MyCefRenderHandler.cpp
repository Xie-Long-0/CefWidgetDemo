#include "MyCefRenderHandler.h"
#include <include/wrapper/cef_helpers.h>
#include <QPainter>
#include <QDebug>
#include "MyCefView.h"

MyCefRenderHandler::MyCefRenderHandler(MyCefView *widget)
    : m_widget(widget)
{}

void MyCefRenderHandler::OnPaint(CefRefPtr<CefBrowser> browser, PaintElementType type, const RectList &dirtyRects, const void *buffer, int width, int height)
{
    // create image wrapper
    QImage frame(
        static_cast<const uchar *>(buffer),
        width,
        height,
        width * 4,
        QImage::Format_ARGB32_Premultiplied);

    //qDebug() << "OnPaint: frame" << frame.isNull();
    //static int count = 0;
    //if (count < 10)
    //{
    //    frame.save(QString("frame_%1.png").arg(count));
    //    count++;
    //}

    // ref target image
    QImage targetImage = frame.copy();
    if (PET_VIEW == type)
    {
        targetImage = m_cefViewImage;
    }
    else if (PET_POPUP == type)
    {
        targetImage = m_cefPopupImage;
    }
    else
    {
        return;
    }

    if (targetImage.size() != frame.size()           //
        || (                                         //
            dirtyRects.size() >= 1 &&               //
            dirtyRects[0].x == 0 &&                 //
            dirtyRects[0].y == 0 &&                 //
            dirtyRects[0].width == frame.width() && //
            dirtyRects[0].height == frame.height()  //
            )                                       //
        )
    {
        // update full image
        targetImage = frame.copy();
    }
    else
    {
        //  update only dirty regions
        QPainter painter(&targetImage);
        for (auto &rc : dirtyRects)
        {
            QRect rect(rc.x, rc.y, rc.width, rc.height);
            painter.drawImage(rect, frame, rect);
        }
    }

    // ref target image
    if (PET_VIEW == type)
    {
        //QMutexLocker locker(&m_cefViewLock);
        m_cefViewImage = targetImage;
    }
    else if (PET_POPUP == type)
    {
        //QMutexLocker locker(&m_cefPopupLock);
        m_cefPopupImage = targetImage;
    }
    else
    {
        return;
    }

    if (m_widget)
    {
        QMetaObject::invokeMethod(
            m_widget,
            [this, targetImage]() {
                m_widget->updateImage(targetImage);
            },
            Qt::QueuedConnection);
    }
}

void MyCefRenderHandler::GetViewRect(CefRefPtr<CefBrowser> browser, CefRect &rect)
{
    rect.Set(0, 0, 1, 1);

    auto size = QSize(1, 1);

    if (m_widget)
    {
        size = m_widget->size();
    }

    rect.Set(0, 0, size.width() ? size.width() : 1, size.height() ? size.height() : 1);
}

bool MyCefRenderHandler::GetScreenPoint(CefRefPtr<CefBrowser> browser, int viewX, int viewY, int &screenX, int &screenY)
{
    auto ptScreen = QPoint(0, 0);

        if (m_widget)
        {
            QPoint vp = QPoint(viewX, viewY);
            ptScreen = m_widget->mapToGlobal(vp);
        }

    screenX = ptScreen.x();
    screenY = ptScreen.y();
    return true;
}

bool MyCefRenderHandler::GetScreenInfo(CefRefPtr<CefBrowser> browser, CefScreenInfo &screen_info)
{
    auto size = QSize(0, 0);
    if (m_widget)
    {
        size = m_widget->size();
    }

    screen_info.rect = { 0, 0, size.width(), size.height() };
    screen_info.available_rect = { 0, 0, size.width(), size.height() };
    return true;
}

void MyCefRenderHandler::OnPopupShow(CefRefPtr<CefBrowser> browser, bool show)
{
    updatePopupVisibility(show);
}

void MyCefRenderHandler::OnPopupSize(CefRefPtr<CefBrowser> browser, const CefRect & rect)
{
    updatePopupRect(rect);
}

void MyCefRenderHandler::OnImeCompositionRangeChanged(CefRefPtr<CefBrowser> browser, const CefRange &selected_range, const RectList &character_bounds)
{
    if (!character_bounds.empty())
    {
        auto r = character_bounds[character_bounds.size() - 1];
        QRect rc(r.x, r.y, r.width, r.height);
        QMetaObject::invokeMethod(m_widget, "onOsrImeCursorRectChanged", Q_ARG(const QRect &, rc));
    }
}

void MyCefRenderHandler::OnVirtualKeyboardRequested(CefRefPtr<CefBrowser> browser, TextInputMode input_mode)
{
    if (input_mode != CEF_TEXT_INPUT_MODE_NONE)
    {
        m_widget->setAttribute(Qt::WA_InputMethodEnabled, true);
    }
    else
    {
        m_widget->setAttribute(Qt::WA_InputMethodEnabled, false);
    }
    qDebug() << "OnVirtualKeyboardRequested: input_mode=" << input_mode;
}

void MyCefRenderHandler::render()
{
    if (m_widget == nullptr)
    {
        return;
    }

    auto size = m_widget->size();
    auto clear = m_widget->palette().color(m_widget->backgroundRole());

    {
        QPainter painter(m_widget);
        painter.fillRect(QRect(QPoint(), size), QColor(clear));

        // paint cef view
        {
            QMutexLocker locker(&m_cefViewLock);
            painter.drawImage(
                QRect{
                  0,
                  0,
                  m_cefViewImage.width(),
                  m_cefViewImage.height()
                },
                m_cefViewImage);
        }

        if (!m_showPopup)
        {
            return;
        }

        // paint cef popup
        {
            QMutexLocker locker(&m_cefPopupLock);
            painter.drawImage(
                QRect{
                  m_popupRect.x,
                  m_popupRect.y,
                  m_cefPopupImage.width(),
                  m_cefPopupImage.height()
                },
                m_cefPopupImage);
        }
    }
}
