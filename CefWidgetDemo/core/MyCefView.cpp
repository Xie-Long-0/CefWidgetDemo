#include "MyCefView.h"
#include <QApplication>
#include <QPainter>
#include <QInputMethodEvent>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDebug>
#include <QJsonObject>
#include <QJsonValue>
#include <QJsonParseError>
#include "MyCefDragAndDropUtils.h"

MyCefView::MyCefView(MyCef::ClientID id, QWidget *parent)
    : QWidget(parent)
    , m_id(id)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_AcceptTouchEvents);

    // track mouse
    setMouseTracking(true);
    setAcceptDrops(true);

    // set focus policy
    setFocusPolicy(Qt::WheelFocus);
    m_renderHandler = new MyCefRenderHandler(this);
    m_client = new MyCefClient(id, m_renderHandler);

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
    bsettings.windowless_frame_rate = 30;

    // 将 CEF 作为 Qt 窗口子窗口
    CefWindowInfo window_info;
    window_info.SetAsWindowless(nullptr);
    window_info.windowless_rendering_enabled = 1;

    CefBrowserHost::CreateBrowser(window_info, m_client, "", bsettings, nullptr, nullptr);

    connect(m_client.get(), &MyCefClient::browserCreated, this, [=] {
        m_client->getBrowser()->GetHost()->WasHidden(!this->isVisible());
        m_client->getBrowser()->GetHost()->WasResized();
        emit browserCreated();
        });
    connect(m_client.get(), &MyCefClient::browserClosed, this, &MyCefView::browserClosed);
    connect(m_client.get(), &MyCefClient::loadFinished, this, &MyCefView::loadFinished);
    connect(m_client.get(), &MyCefClient::sigJsCommonMsg, this, &MyCefView::onReceiveJsCommonMsg);
    connect(m_client.get(), &MyCefClient::addressChanged, this, &MyCefView::addressChanged);
    connect(m_client.get(), &MyCefClient::popupWindowOpen, this, [=](const QString &url) {
        //loadUrl(url, {}); // 直接在当前浏览器加载新 URL
        emit popupWindowOpen(url); // 通知外部打开新窗口
        });
    connect(m_client.get(), &MyCefClient::sigFocusedNodeChanged, this, &MyCefView::onCefInputStateChanged, Qt::QueuedConnection);
}

void MyCefView::uninit()
{
    m_client->closeBrowser();
}

void MyCefView::loadUrl(const QString &url, const QMap<QByteArray, QByteArray> &headers)
{
    m_client->setLoadUrl(url, headers);
    m_client->reload();
}

void MyCefView::reloadPage()
{
    m_client->reload();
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

void MyCefView::onStartDragging(CefRefPtr<CefDragData> &dragData, CefRenderHandler::DragOperationsMask allowedOps)
{
    Qt::DropAction dropAction = Qt::IgnoreAction;

    // create drag
    if (QMimeData *mimeData = CreateQMimeDataFromCefDragData(*dragData))
    {
        QDrag drag(this);
        drag.setMimeData(mimeData);

        CefRefPtr<CefImage> image = dragData->GetImage();
        if (image)
        {
            int w = 0;
            int h = 0;
            if (auto pngData = image->GetAsPNG(1.0, true, w, h))
            {
                QPixmap pixmap;
#if CEF_VERSION_MAJOR >= 119
                pixmap.loadFromData((const uchar *)(pngData->GetRawData()), (int)(pngData->GetSize()));
#else
                std::vector<uchar> buffer(pngData->GetSize());
                pngData->GetData(buffer.data(), buffer.size(), 0);
                pixmap.loadFromData(buffer.data(), static_cast<uint>(buffer.size()));
#endif
                pixmap.setDevicePixelRatio(1.0);
                drag.setPixmap(pixmap);
            }

            CefPoint hotspot = dragData->GetImageHotspot();
            drag.setHotSpot(QPoint(hotspot.x, hotspot.y));
        }

        // execute dragging
        osr.allowedDragOperations_ = MapCefDragOperationToQDropAction(allowedOps);
        dropAction = drag.exec(static_cast<Qt::DropActions>(osr.allowedDragOperations_), Qt::CopyAction);
    }

    auto pCefBrowser_ = m_client->getBrowser();
    // notify cef that the drag ends
    if (pCefBrowser_)
    {
        CefRefPtr<CefBrowserHost> host = pCefBrowser_->GetHost();
        if (host)
        {
            auto result = MapQDropActionToCefDragOperation(dropAction);
            auto cursor = mapFromGlobal(QCursor::pos());
            host->DragSourceEndedAt(cursor.x(), cursor.y(), result);
            host->DragSourceSystemDragEnded();
        }
    }
}

void MyCefView::onUpdateDragCursor(CefRenderHandler::DragOperationsMask allowedOps)
{
    osr.allowedDragOperations_ = MapCefDragOperationToQDropAction(allowedOps);
}

void MyCefView::onBeforeCefContextMenu(const MenuBuilder::MenuData &data)
{
    // clear previous context menu
    if (osr.contextMenu_)
    {
        osr.contextMenu_->close();
        osr.contextMenu_->deleteLater();
        osr.contextMenu_ = nullptr;
    }

    // create context menu
    osr.contextMenu_ = new QMenu(this);
    osr.contextMenu_->setAttribute(Qt::WA_DeleteOnClose);

    // connect context menu signals
    connect(osr.contextMenu_, &QMenu::triggered, this, &MyCefView::onContextMenuTriggered);
    connect(osr.contextMenu_, &QMenu::destroyed, this, &MyCefView::onContextMenuDestroyed);

    // build menu from data
    MenuBuilder::BuildQtMenuFromMenuData(osr.contextMenu_, data);
}

void MyCefView::onRunCefContextMenu(const QPoint &pos, CefRefPtr<CefRunContextMenuCallback> callback)
{
    osr.contextMenuCallback_ = callback;
    // show context menu
    osr.isShowingContextMenu_ = true;
#if QT_VERSION < QT_VERSION_CHECK(6, 4, 0)
    QContextMenuEvent *e = new QContextMenuEvent(QContextMenuEvent::Other, pos);
#else
    QPoint globalPos = this->mapToGlobal(pos);
    QContextMenuEvent *e = new QContextMenuEvent(QContextMenuEvent::Other, pos, globalPos, QGuiApplication::keyboardModifiers());
#endif
    qApp->sendEvent(this, e);
}

void MyCefView::onCefContextMenuDismissed()
{
    osr.contextMenuCallback_ = nullptr;
}

void MyCefView::onCefWindowLostTabFocus(bool next)
{
    auto reason = next ? Qt::TabFocusReason : Qt::BacktabFocusReason;
    auto widget = next ? this->nextInFocusChain() : this->previousInFocusChain();

    // find correct widget
    while (widget && 0 == (widget->focusPolicy() & Qt::TabFocus))
    {
        widget = next ? widget->nextInFocusChain() : widget->previousInFocusChain();
    }

    if (widget)
    {
        // TO-DO bug: this does not work on Linux(X11), need to find a workaround
        widget->window()->raise();
        widget->setFocus(reason);
        widget->activateWindow();
    }

    osr.hasCefGotFocus_ = false;
}

void MyCefView::onCefWindowGotFocus()
{
    qDebug() << "----- " << this << "::onCefWindowGotFocus()";

    // update CEF focus status
    osr.hasCefGotFocus_ = true;

    // sync focus status
    if (!hasFocus())
    {
        setFocus();
    }
}

void MyCefView::GetPageSource()
{
    m_client->getPageSource();
}

void MyCefView::sendMessageToJS(const QString &method, const QJsonValue &param)
{
    // 构造消息
    static int id = 1;
    QJsonObject messageObj;
    messageObj["method"] = method;
    messageObj["params"] = param;
    messageObj["id"] = id++;
    QJsonDocument doc(messageObj);
    QByteArray message = doc.toJson(QJsonDocument::Compact);

    m_client->SendMessageToJS(message);
}

void MyCefView::onReceiveJsCommonMsg(const QByteArray &message)
{
    QString method;
    QJsonValue params;
    int id = 0;
    bool ret = parseJsMsg(message, method, params, id);
    if (!ret)
    {
        return;
    }

    if (method.startsWith("js_"))
    {
        emit sigJsCommonMsg(method, params);
    }
    else
    {
        qWarning() << "method not suppoerted:" << method.toStdString().c_str();
    }
}

void MyCefView::paintEvent(QPaintEvent *e)
{
    m_renderHandler->render();
}

void MyCefView::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (m_client->getBrowser())
    {
        m_client->getBrowser()->GetHost()->NotifyMoveOrResizeStarted();
        m_client->getBrowser()->GetHost()->Invalidate(CefBrowserHost::PaintElementType::PET_VIEW);
        m_client->getBrowser()->GetHost()->WasResized();
    }
}

void MyCefView::focusInEvent(QFocusEvent *e)
{
    QWidget::focusInEvent(e);
    if (!osr.hasCefGotFocus_)
    {
        m_client->getBrowser()->GetHost()->SetFocus(true);
    }
}

void MyCefView::focusOutEvent(QFocusEvent *e)
{
    QWidget::focusOutEvent(e);
    if (osr.isShowingContextMenu_)
    {
        return;
    }
}

void MyCefView::wheelEvent(QWheelEvent *e)
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    auto p = e->position();
#else
    auto p = e->pos();
#endif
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

    ce.x = (int)p.x();
    ce.y = (int)p.y();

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
    if (query == Qt::ImEnabled)
    {
        return true;
    }
    else if (query == Qt::ImCursorRectangle)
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
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    {
        QTouchEvent *touch = static_cast<QTouchEvent *>(e);
        if (touch->touchPoints().size() < 2)
            return false;

        onTouchEvent(touch);
        return true;
    }
    case QEvent::Leave:
    {
        QPoint mousePos = QCursor::pos();
        QMouseEvent moveEvent(QEvent::MouseMove, mousePos, mousePos, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        onViewMouseEvent(&moveEvent);
    } break;
    case QEvent::ContextMenu:
    {
        QContextMenuEvent *me = static_cast<QContextMenuEvent *>(e);
        onContextMenuEvent(me);
    } break;
    case QEvent::DragEnter:
    {
        QDragEnterEvent *qe = static_cast<QDragEnterEvent *>(e);
        onDragEnterEvent(qe);
    } break;
    case QEvent::DragMove:
    {
        QDragMoveEvent *qe = static_cast<QDragMoveEvent *>(e);
        onDragMoveEvent(qe);
    } break;
    case QEvent::DragLeave:
    {
        QDragLeaveEvent *qe = static_cast<QDragLeaveEvent *>(e);
        onDragLeaveEvent(qe);
    } break;
    case QEvent::Drop:
    {
        QDropEvent *qe = static_cast<QDropEvent *>(e);
        onDropEvent(qe);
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

static uint32_t winGetKeyboardModifiers(QKeyEvent *qe)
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
    ce.native_key_code = e->nativeScanCode();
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

void MyCefView::onViewMouseEvent(QMouseEvent *e)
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

void MyCefView::onTouchEvent(QTouchEvent *e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    if (!pCefBrowser_)
        return;

    const auto &points = e->touchPoints();

    for (const auto &p : points)
    {
        CefTouchEvent cef_event;

        cef_event.x = static_cast<float>(p.pos().x());
        cef_event.y = static_cast<float>(p.pos().y());

        cef_event.id = p.id();

        cef_event.radius_x = 0;
        cef_event.radius_y = 0;
        cef_event.rotation_angle = 0;
        cef_event.pressure = 1.0f;

        switch (p.state())
        {
        case Qt::TouchPointState::TouchPointPressed:
            cef_event.type = CEF_TET_PRESSED;
            break;

        case Qt::TouchPointState::TouchPointMoved:
            cef_event.type = CEF_TET_MOVED;
            break;

        case Qt::TouchPointState::TouchPointReleased:
            cef_event.type = CEF_TET_RELEASED;
            break;

        default:
            continue;
        }

        cef_event.modifiers = EVENTFLAG_NONE;

        pCefBrowser_->GetHost()->SendTouchEvent(cef_event);
    }
}

void MyCefView::onDragEnterEvent(QDragEnterEvent *e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    if (pCefBrowser_ && pCefBrowser_->GetHost())
    {
        osr.allowedDragOperations_ = 0;

        CefRefPtr<CefDragData> dragData = CreateCefDragDataFromQMimeData(*(e->mimeData()));

        CefMouseEvent ce;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        auto b = e->mouseButtons();
        auto m = e->keyboardModifiers();
        ce.x = e->pos().x();
        ce.y = e->pos().y();
#else
        auto b = e->buttons();
        auto m = e->modifiers();
        ce.x = e->position().x();
        ce.y = e->position().y();
#endif
        ce.modifiers |= m & Qt::ControlModifier ? EVENTFLAG_CONTROL_DOWN : 0;
        ce.modifiers |= m & Qt::ShiftModifier ? EVENTFLAG_SHIFT_DOWN : 0;
        ce.modifiers |= m & Qt::AltModifier ? EVENTFLAG_ALT_DOWN : 0;
        ce.modifiers |= b & Qt::LeftButton ? EVENTFLAG_LEFT_MOUSE_BUTTON : 0;
        ce.modifiers |= b & Qt::RightButton ? EVENTFLAG_RIGHT_MOUSE_BUTTON : 0;
        ce.modifiers |= b & Qt::MiddleButton ? EVENTFLAG_MIDDLE_MOUSE_BUTTON : 0;

        auto proposedAction = e->proposedAction();
        CefBrowserHost::DragOperationsMask allowedOps = MapQDropActionToCefDragOperation(proposedAction);
        pCefBrowser_->GetHost()->DragTargetDragEnter(dragData, ce, allowedOps);
        pCefBrowser_->GetHost()->DragTargetDragOver(ce, allowedOps);

        e->setDropAction(static_cast<Qt::DropAction>(osr.allowedDragOperations_));
        e->accept();
    }
}

void MyCefView::onDragMoveEvent(QDragMoveEvent *e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    if (pCefBrowser_ && pCefBrowser_->GetHost())
    {
        CefMouseEvent ce;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        auto b = e->mouseButtons();
        auto m = e->keyboardModifiers();
        ce.x = e->pos().x();
        ce.y = e->pos().y();
#else
        auto b = e->buttons();
        auto m = e->modifiers();
        ce.x = e->position().x();
        ce.y = e->position().y();
#endif
        ce.modifiers |= m & Qt::ControlModifier ? EVENTFLAG_CONTROL_DOWN : 0;
        ce.modifiers |= m & Qt::ShiftModifier ? EVENTFLAG_SHIFT_DOWN : 0;
        ce.modifiers |= m & Qt::AltModifier ? EVENTFLAG_ALT_DOWN : 0;
        ce.modifiers |= b & Qt::LeftButton ? EVENTFLAG_LEFT_MOUSE_BUTTON : 0;
        ce.modifiers |= b & Qt::RightButton ? EVENTFLAG_RIGHT_MOUSE_BUTTON : 0;
        ce.modifiers |= b & Qt::MiddleButton ? EVENTFLAG_MIDDLE_MOUSE_BUTTON : 0;

        auto proposedAction = e->proposedAction();
        CefBrowserHost::DragOperationsMask allowedOps = MapQDropActionToCefDragOperation(proposedAction);
        pCefBrowser_->GetHost()->DragTargetDragOver(ce, allowedOps);

        e->setDropAction(static_cast<Qt::DropAction>(osr.allowedDragOperations_));
        e->accept();
    }
}

void MyCefView::onDragLeaveEvent(QDragLeaveEvent *e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    if (pCefBrowser_ && pCefBrowser_->GetHost())
    {
        osr.allowedDragOperations_ = 0;

        pCefBrowser_->GetHost()->DragTargetDragLeave();
    }
}

void MyCefView::onDropEvent(QDropEvent *e)
{
    auto pCefBrowser_ = m_client->getBrowser();
    if (pCefBrowser_ && pCefBrowser_->GetHost())
    {
        CefMouseEvent ce;
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        auto b = e->mouseButtons();
        auto m = e->keyboardModifiers();
        ce.x = e->pos().x();
        ce.y = e->pos().y();
#else
        auto b = e->buttons();
        auto m = e->modifiers();
        ce.x = e->position().x();
        ce.y = e->position().y();
#endif
        ce.modifiers |= m & Qt::ControlModifier ? EVENTFLAG_CONTROL_DOWN : 0;
        ce.modifiers |= m & Qt::ShiftModifier ? EVENTFLAG_SHIFT_DOWN : 0;
        ce.modifiers |= m & Qt::AltModifier ? EVENTFLAG_ALT_DOWN : 0;
        ce.modifiers |= b & Qt::LeftButton ? EVENTFLAG_LEFT_MOUSE_BUTTON : 0;
        ce.modifiers |= b & Qt::RightButton ? EVENTFLAG_RIGHT_MOUSE_BUTTON : 0;
        ce.modifiers |= b & Qt::MiddleButton ? EVENTFLAG_MIDDLE_MOUSE_BUTTON : 0;

        pCefBrowser_->GetHost()->DragTargetDrop(ce);

        e->acceptProposedAction();
    }
}

void MyCefView::onContextMenuEvent(QContextMenuEvent *e)
{
    if (osr.isShowingContextMenu_ && osr.contextMenu_)
    {
        osr.contextMenu_->popup(mapToGlobal(e->pos()));
    }
}

void MyCefView::onContextMenuTriggered(QAction *action)
{
    if (action && osr.contextMenuCallback_)
    {
        // TO-DO (sheen) retrieve correct event flags
        auto eventFlags = EVENTFLAG_NONE;
        auto commandId = action->data().toInt();
        osr.contextMenuCallback_->Continue(commandId, eventFlags);
        osr.contextMenuCallback_ = nullptr;
    }
}

void MyCefView::onContextMenuDestroyed(QObject *)
{
    if (osr.contextMenu_)
    {
        osr.contextMenu_ = nullptr;
    }

    if (osr.contextMenuCallback_)
    {
        osr.contextMenuCallback_->Cancel();
        osr.contextMenuCallback_ = nullptr;
    }

    osr.isShowingContextMenu_ = false;
}

void MyCefView::onCefInputStateChanged(bool editable)
{
    setAttribute(Qt::WA_InputMethodEnabled, editable);
}

bool MyCefView::parseJsMsg(const QByteArray &bytes, QString &method, QJsonValue &params, int &id)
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
