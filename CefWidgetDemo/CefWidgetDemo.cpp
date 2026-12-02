#include "CefWidgetDemo.h"
#include <QCoreApplication>
#include <QFile>
#include <QStringList>
#include <QUrl>

CefWidgetDemo::CefWidgetDemo(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    ui.setupUi(this);

    // 默认打开 C++/JS 交互演示页（源码目录下 html/interaction_demo.html）
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/html/interaction_demo.html",
        appDir + "/../html/interaction_demo.html",
        appDir + "/interaction_demo.html"
    };
    for (const QString &path : candidates)
    {
        if (QFile::exists(path))
        {
            ui.lineEdit_url->setText(QUrl::fromLocalFile(path).toString());
            break;
        }
    }

    m_cefWidget = new MyCefView(MyCef::General);
    ui.vLayout->addWidget(m_cefWidget);

    connect(m_cefWidget, &MyCefView::browserCreated, this, [=] {
        const QString url = ui.lineEdit_url->text();
        if (!url.isEmpty())
        {
            m_cefWidget->loadUrl(url);
        }
        });
    connect(m_cefWidget, &MyCefView::popupWindowOpen, this, [this](const QString &url) {
        // 打开新窗口
        auto *newWindow = new CefWidgetDemo(url);
        newWindow->show();
        });
    connect(m_cefWidget, &MyCefView::addressChanged, this, [this](const QString &url) {
        ui.lineEdit_url->setText(url);
        });

    connect(ui.btn_enter, &QPushButton::clicked, [this]() {
        const QString url = ui.lineEdit_url->text();
        if (!url.isEmpty())
        {
            m_cefWidget->loadUrl(url);
        }
        });
}

CefWidgetDemo::CefWidgetDemo(const QString &url, QWidget *parent)
    : CefWidgetDemo(parent)
{
    ui.lineEdit_url->setText(url);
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

bool CefWidgetDemo::event(QEvent *e)
{
    return QWidget::event(e);
}
