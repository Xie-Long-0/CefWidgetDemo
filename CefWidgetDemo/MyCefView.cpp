#include "MyCefView.h"
#include <QApplication>
#include <QPainter>
#include <QInputMethodEvent>

MyCefView::MyCefView(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_NoSystemBackground);

    // track mouse
    setMouseTracking(true);

    // set focus policy
    setFocusPolicy(Qt::WheelFocus);
    m_renderHandler = new MyCefRenderHandler(this);
    m_client = new MyCefClient(MyCef::ClientID::General, m_renderHandler);

    init();
}

MyCefView::~MyCefView()
{
}

void MyCefView::init()
{
    CefBrowserSettings bsettings;
    CefString(&bsettings.default_encoding) = "UTF-8";
    // 设置背景颜色（ARGB）
    bsettings.background_color = CefColorSetARGB(255, 30, 30, 30);
    bsettings.windowless_frame_rate = 60;

    // 将 CEF 作为 Qt 窗口子窗口
    CefWindowInfo window_info;
    window_info.SetAsWindowless(nullptr);

    CefBrowserHost::CreateBrowser(window_info, m_client, "", bsettings, nullptr, nullptr);

    connect(m_client, &MyCefClient::browserCreated, this, [=] {
        if (m_autoLoad)
        {
            m_client->reload();
        }
        });
    connect(m_client, &MyCefClient::popupWindowOpen, this, [=](const QString &url) {
        //onLoadUrl(url); // 直接在当前浏览器加载新 URL
        emit popupWindowOpen(url); // 通知外部打开新窗口
        });
}

void MyCefView::onLoadUrl(const QString & url)
{
    QMap<QByteArray, QByteArray> headers;
    m_client->setLoadUrl(url, headers);
    m_client->reload();
}

void MyCefView::uninit()
{
    m_client->closeBrowser();
}

void MyCefView::onOsrImeCursorRectChanged(const QRect &rect)
{
    osr.imeCursorRect_ = rect;
    auto inputMethod = QGuiApplication::inputMethod();
    if (inputMethod)
    {
        inputMethod->update(Qt::ImCursorRectangle);
    }
}

void MyCefView::paintEvent(QPaintEvent *e)
{
    if (!m_image.isNull())
    {
        QPainter p(this);
        p.drawImage(0, 0, m_image);
    }
}

void MyCefView::resizeEvent(QResizeEvent * e)
{
    QWidget::resizeEvent(e);
    if (m_client->getBrowser())
    {
        m_client->getBrowser()->GetHost()->NotifyMoveOrResizeStarted();
        m_client->getBrowser()->GetHost()->Invalidate(CefBrowserHost::PaintElementType::PET_VIEW);
        m_client->getBrowser()->GetHost()->WasResized();
    }
}

void MyCefView::focusInEvent(QFocusEvent * e)
{
    QWidget::focusInEvent(e);
    if (!osr.hasCefGotFocus_)
    {
        m_client->getBrowser()->GetHost()->SetFocus(true);
        osr.hasCefGotFocus_ = true;
    }
}

void MyCefView::focusOutEvent(QFocusEvent * e)
{
    QWidget::focusOutEvent(e);
    if (osr.isShowingContextMenu_)
    {
        return;
    }
    osr.hasCefGotFocus_ = false;
}

void MyCefView::wheelEvent(QWheelEvent * e)
{
    auto p = e->pos();
    auto d = e->angleDelta();
    auto m = e->modifiers();
    auto b = e->buttons();

    CefMouseEvent ce;
    ce.modifiers |= m & Qt::ControlModifier ? EVENTFLAG_CONTROL_DOWN : 0;
    ce.modifiers |= m & Qt::ShiftModifier ? EVENTFLAG_SHIFT_DOWN : 0;
    ce.modifiers |= m & Qt::AltModifier ? EVENTFLAG_ALT_DOWN : 0;
    ce.modifiers |= b & Qt::LeftButton ? EVENTFLAG_LEFT_MOUSE_BUTTON : 0;
    ce.modifiers |= b & Qt::RightButton ? EVENTFLAG_RIGHT_MOUSE_BUTTON : 0;
    ce.modifiers |= b & Qt::MiddleButton ? EVENTFLAG_MIDDLE_MOUSE_BUTTON : 0;

    ce.x = p.x();
    ce.y = p.y();

    // Prevent diagonal scrolling: only allow scrolling in one direction at a time
    if (qAbs(d.x()) > qAbs(d.y()))
    {
        d.setY(0);
    }
    else
    {
        d.setX(0);
    }

    m_client->getBrowser()->GetHost()->SendMouseWheelEvent(ce, d.x(), d.y());
}

QVariant MyCefView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImCursorRectangle)
    {
        // 返回输入法光标位置
        QVariant cursorRect = osr.imeCursorRect_;
        return cursorRect;
    }
    return QWidget::inputMethodQuery(query);
}

bool MyCefView::event(QEvent *e)
{
    switch (e->type())
    {
    case QEvent::InputMethod:
    {
        QInputMethodEvent *imeEvent = static_cast<QInputMethodEvent *>(e);
        onViewInputMethodEvent(imeEvent);
    } break;
    case QEvent::Show:
        if (m_client && m_client->getBrowser())
            m_client->getBrowser()->GetHost()->WasHidden(false);
        break;
    case QEvent::Hide:
        if (m_client && m_client->getBrowser())
            m_client->getBrowser()->GetHost()->WasHidden(true);
        break;
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    {
        QKeyEvent *qe = static_cast<QKeyEvent *>(e);
        onViewKeyEvent(qe);
        if (qe->key() == Qt::Key_Tab || qe->key() == Qt::Key_Backtab)
        {
            return true;
        }
    } break;
    case QEvent::MouseMove:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    {
        QMouseEvent *qe = static_cast<QMouseEvent *>(e);
        onViewMouseEvent(qe);
    } break;
    case QEvent::Leave:
    {
        QPoint mousePos = QCursor::pos();
        QMouseEvent moveEvent(QEvent::MouseMove, mousePos, mousePos, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        onViewMouseEvent(&moveEvent);
    } break;

    default:
        break;
    }
    return QWidget::event(e);
}

void MyCefView::onViewInputMethodEvent(QInputMethodEvent *e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    auto composingText = e->preeditString();
    auto composedText = e->commitString();
    if (composingText.isEmpty() && composedText.isEmpty())
    {
        // cancel composition
        pCefBrowser_->GetHost()->ImeCancelComposition();
        return;
    }

    // collect IME selection range from Qt IME event
    CefRange selectionRange;
    for (auto &attr : e->attributes())
    {
        switch (attr.type)
        {
        case QInputMethodEvent::TextFormat:
            break;
        case QInputMethodEvent::Cursor:
            selectionRange.Set(attr.start, attr.start);
            break;
        case QInputMethodEvent::Language:
        case QInputMethodEvent::Ruby:
        case QInputMethodEvent::Selection:
            break;
        default:
            break;
        }
    }

    CefCompositionUnderline underline;
    underline.background_color = 0;

    if (!composedText.isEmpty())
    {
        // Because Chrome OSR needs the IME's pre-edit to get the cursor position for the candidate panel,
        // and some IMEs (e.g., Sogou) lack this feature, we simulate it here using the current input.
        underline.range = { 0, static_cast<decltype(CefRange::to)>(composedText.length()) };
        pCefBrowser_->GetHost()->ImeSetComposition( //
            composedText.toStdString(),               //
            { underline },                            //
            CefRange(UINT32_MAX, UINT32_MAX),         //
            selectionRange                            //
        );

        // commit composed text
        pCefBrowser_->GetHost()->ImeCommitText(composedText.toStdString(), CefRange(UINT32_MAX, UINT32_MAX), 0);
    }
    else
    {
        // update composition text
        underline.range = { 0, static_cast<decltype(CefRange::to)>(composingText.length()) };
        pCefBrowser_->GetHost()->ImeSetComposition( //
            composingText.toStdString(),              //
            { underline },                            //
            CefRange(UINT32_MAX, UINT32_MAX),         //
            selectionRange                            //
        );
    }
}

static uint32_t
winGetKeyboardModifiers(QKeyEvent *qe)
{
    auto cm = 0;
    auto m = qe->modifiers();
    cm |= m & Qt::ShiftModifier ? EVENTFLAG_SHIFT_DOWN : 0;
    cm |= m & Qt::AltModifier ? EVENTFLAG_ALT_DOWN : 0;
    cm |= m & Qt::KeypadModifier ? EVENTFLAG_IS_KEY_PAD : 0;
    cm |= m & Qt::ControlModifier ? EVENTFLAG_CONTROL_DOWN : 0;

    if (::GetKeyState(VK_NUMLOCK) & 1)
        cm |= EVENTFLAG_NUM_LOCK_ON;
    if (::GetKeyState(VK_CAPITAL) & 1)
        cm |= EVENTFLAG_CAPS_LOCK_ON;

    auto vk = qe->nativeVirtualKey();
    switch (vk)
    {
    case VK_SHIFT:
        if (::GetKeyState(VK_LSHIFT) & 0x8000)
            cm |= EVENTFLAG_IS_LEFT;
        else if (::GetKeyState(VK_RSHIFT) & 0x8000)
            cm |= EVENTFLAG_IS_RIGHT;
        break;
    case VK_CONTROL:
        if (::GetKeyState(VK_LCONTROL) & 0x8000)
            cm |= EVENTFLAG_IS_LEFT;
        else if (::GetKeyState(VK_RCONTROL) & 0x8000)
            cm |= EVENTFLAG_IS_RIGHT;
        break;
    case VK_MENU:
        if (::GetKeyState(VK_LMENU) & 0x8000)
            cm |= EVENTFLAG_IS_LEFT;
        else if (::GetKeyState(VK_RMENU) & 0x8000)
            cm |= EVENTFLAG_IS_RIGHT;
        break;
    case VK_LWIN:
        cm |= EVENTFLAG_IS_LEFT;
        break;
    case VK_RWIN:
        cm |= EVENTFLAG_IS_RIGHT;
        break;
    }

    // mimic alt-gr check behavior
    if (!qe->text().isEmpty() && (::GetKeyState(VK_RMENU) & 0x8000))
    {
        if ((m & (Qt::ControlModifier | Qt::AltModifier)) == (Qt::ControlModifier | Qt::AltModifier))
        {
            // ctrl-alt pressed
            cm &= ~(EVENTFLAG_CONTROL_DOWN | EVENTFLAG_ALT_DOWN);
            cm |= EVENTFLAG_ALTGR_DOWN;
        }

        //////////////////////////////////////////////////////////////////////////
        // because ::VkKeyScanExW needs wParam from Windows message as the parameter to
        // extract the scan code and here we cannot get it so the following code doesn't
        // work for windows

        //// reverse AltGr detection taken from PlatformKeyMap::UsesAltGraph
        //// instead of checking all combination for ctrl-alt, just check current char
        // HKL current_layout = ::GetKeyboardLayout(0);

        //// https://docs.microsoft.com/en-gb/windows/win32/api/winuser/nf-winuser-vkkeyscanexw
        //// ... high-order byte contains the shift state,
        //// which can be a combination of the following flag bits.
        //// 1 Either SHIFT key is pressed.
        //// 2 Either CTRL key is pressed.
        //// 4 Either ALT key is pressed.
        // SHORT scan_res = ::VkKeyScanExW(vk, current_layout);
        // constexpr auto ctrlAlt = (2 | 4);
        // if (((scan_res >> 8) & ctrlAlt) == ctrlAlt) { // ctrl-alt pressed
        //   // ctrl-alt pressed
        //   cm &= ~(EVENTFLAG_CONTROL_DOWN | EVENTFLAG_ALT_DOWN);
        //   cm |= EVENTFLAG_ALTGR_DOWN;
        // }
    }

    return cm;
}

void MyCefView::onViewKeyEvent(QKeyEvent *e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    CefKeyEvent ce;
    ce.windows_key_code = e->nativeVirtualKey();
    ce.modifiers = winGetKeyboardModifiers(e);

    if (ce.modifiers & EVENTFLAG_ALT_DOWN)
        ce.is_system_key = true;

    // QEvent::KeyRelease - send key release event
    if (e->type() == QEvent::KeyRelease)
    {
        ce.type = KEYEVENT_KEYUP;
        pCefBrowser_->GetHost()->SendKeyEvent(ce);
        return;
    }

    // QEvent::KeyPress - send key down event
    ce.type = KEYEVENT_RAWKEYDOWN;
    pCefBrowser_->GetHost()->SendKeyEvent(ce);

    // send key char event
    if (!e->text().isEmpty())
    {
        ce.windows_key_code = e->text().at(0).unicode();
        ce.unmodified_character = e->key();
        ce.character = ce.windows_key_code;
        ce.type = KEYEVENT_CHAR;
        pCefBrowser_->GetHost()->SendKeyEvent(ce);
    }
}

void MyCefView::onViewMouseEvent(QMouseEvent * e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    if (!pCefBrowser_)
        return;
    auto b = e->buttons();
    auto m = e->modifiers();

    CefMouseEvent ce;
    ce.x = e->pos().x();
    ce.y = e->pos().y();
    ce.modifiers |= m & Qt::ControlModifier ? EVENTFLAG_CONTROL_DOWN : 0;
    ce.modifiers |= m & Qt::ShiftModifier ? EVENTFLAG_SHIFT_DOWN : 0;
    ce.modifiers |= m & Qt::AltModifier ? EVENTFLAG_ALT_DOWN : 0;
    ce.modifiers |= b & Qt::LeftButton ? EVENTFLAG_LEFT_MOUSE_BUTTON : 0;
    ce.modifiers |= b & Qt::RightButton ? EVENTFLAG_RIGHT_MOUSE_BUTTON : 0;
    ce.modifiers |= b & Qt::MiddleButton ? EVENTFLAG_MIDDLE_MOUSE_BUTTON : 0;

    if (QEvent::MouseMove == e->type())
    {
        pCefBrowser_->GetHost()->SendMouseMoveEvent(ce, false);
        return;
    }

    // qDebug() << "====== onViewMouseEvent:" << e;

    CefBrowserHost::MouseButtonType mbt = MBT_LEFT;
    switch (e->button())
    {
    case Qt::LeftButton:
    {
        mbt = MBT_LEFT;
    } break;
    case Qt::RightButton:
    {
        mbt = MBT_RIGHT;
    } break;
    case Qt::MiddleButton:
    {
        mbt = MBT_MIDDLE;
    } break;
    default:
        break;
    }

    if (QEvent::MouseButtonPress == e->type())
    {
        pCefBrowser_->GetHost()->SendMouseClickEvent(ce, mbt, false, 1);
    }
    else if (QEvent::MouseButtonDblClick == e->type())
    {
        pCefBrowser_->GetHost()->SendMouseClickEvent(ce, mbt, false, 2);
    }
    else if (QEvent::MouseButtonRelease == e->type())
    {
        // if the release was generated right after a popup, we must discard it
        pCefBrowser_->GetHost()->SendMouseClickEvent(ce, mbt, true, 1);
    }
}
