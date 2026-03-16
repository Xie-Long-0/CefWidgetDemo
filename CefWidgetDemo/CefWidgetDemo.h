#pragma once

#include <QtWidgets/QWidget>
#include "ui_CefWidgetDemo.h"
#include "MyCefView.h"

class CefWidgetDemo : public QWidget
{
    Q_OBJECT

public:
    CefWidgetDemo(QWidget *parent = nullptr);
    CefWidgetDemo(const QString &url, QWidget *parent = nullptr);
    ~CefWidgetDemo();

    void uninit();

protected:
    bool event(QEvent *e) override;

private:
    Ui::CefWidgetDemoClass ui;
    MyCefView *m_cefWidget = nullptr;
};
