#include "controlwindow.h"

#include "appinfo.h"

#include <QLabel>
#include <QVBoxLayout>
#include <mpv/client.h>

ControlWindow::ControlWindow(QWidget *parent) : QWidget(parent)
{
    setWindowTitle(AppInfo::name);
    const unsigned long mpv = mpv_client_api_version();
    auto *label = new QLabel(
        QString("%1 %2\nlibmpv %3.%4").arg(AppInfo::name, AppInfo::version).arg(mpv >> 16).arg(mpv & 0xffff), this);
    label->setAlignment(Qt::AlignCenter);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    resize(480, 270);
}
