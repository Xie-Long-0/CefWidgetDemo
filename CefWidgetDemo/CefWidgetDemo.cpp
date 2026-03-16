#include "CefWidgetDemo.h"

CefWidgetDemo::CefWidgetDemo(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    ui.setupUi(this);
    m_cefWidget = new MyCefView();
    ui.vLayout->addWidget(m_cefWidget);

    connect(m_cefWidget, &MyCefView::popupWindowOpen, this, [this](const QString &url) {
        // 打开新窗口
        auto *newWindow = new CefWidgetDemo(url);
        newWindow->show();
        });

    connect(ui.btn_enter, &QPushButton::clicked, [this]() {
        const QString url = ui.lineEdit_url->text();
        if (!url.isEmpty())
        {
            m_cefWidget->onLoadUrl(url);
        }
        });
}

CefWidgetDemo::CefWidgetDemo(const QString &url, QWidget *parent)
    : CefWidgetDemo(parent)
{
    ui.lineEdit_url->setText(url);
    m_cefWidget->setAutoLoad(true);
    m_cefWidget->onLoadUrl(url);
}

CefWidgetDemo::~CefWidgetDemo()
{
    uninit();
}

void CefWidgetDemo::uninit()
{
    m_cefWidget->uninit();
    m_cefWidget->deleteLater();
}

bool CefWidgetDemo::event(QEvent * e)
{
    return QWidget::event(e);
}
