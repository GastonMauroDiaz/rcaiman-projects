// SPDX-License-Identifier: GPL-3.0-or-later

#include "inputdiagnostics.h"

#include <QApplication>
#include <QDebug>
#include <QMouseEvent>
#include <QPainter>
#include <QPointingDevice>
#include <QTabletEvent>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <cstdio>
#include <utility>

namespace {
QStringList messages;
void logMessage(QtMsgType, const QMessageLogContext &, const QString &message)
{
    if (message.startsWith("[input-diag]"))
        messages.append(message);
}

class ProbeWidget : public QWidget
{
public:
    int mouseMoves = 0;
    int tabletMoves = 0;

protected:
    void mouseMoveEvent(QMouseEvent *event) override
    {
        const InputDiagnostics::Scope scope(InputDiagnostics::Section::ViewerMove);
        ++mouseMoves;
        event->accept();
    }
    void tabletEvent(QTabletEvent *event) override
    {
        if (event->type() == QEvent::TabletMove)
            ++tabletMoves;
        event->ignore();
    }
    void paintEvent(QPaintEvent *) override
    {
        const InputDiagnostics::Scope scope(InputDiagnostics::Section::ViewerPaint);
        QPainter painter(this);
        painter.fillRect(rect(), Qt::white);
    }
};

bool check(bool ok, const char *message)
{
    if (!ok)
        std::fprintf(stderr, "%s\n", message);
    return ok;
}
}

int main(int argc, char *argv[])
{
    const bool expected = argc > 1 && QByteArray(argv[1]) == "--input-diagnostics";
    const auto oldHandler = qInstallMessageHandler(logMessage);
    auto app = InputDiagnostics::createApplication(argc, argv);
    if (!check(InputDiagnostics::enabled() == expected, "Only the exact diagnostic flag may enable reports"))
        return 1;
    ProbeWidget viewer;
    viewer.setMouseTracking(true);
    const bool tracking = viewer.hasTabletTracking();
    InputDiagnostics::watch(&viewer, InputDiagnostics::Surface::Viewer);
    InputDiagnostics::watch(&viewer, InputDiagnostics::Surface::Viewer);
    if (!check(viewer.hasTabletTracking() == tracking, "Observing input must not enable tablet tracking"))
        return 2;
    ProbeWidget navigator;
    navigator.setMouseTracking(true);
    InputDiagnostics::watch(&navigator, InputDiagnostics::Surface::Navigator);
    ProbeWidget unrelated;
    unrelated.setMouseTracking(true);
    viewer.resize(200, 150);
    viewer.show();
    QApplication::processEvents();
    const int firstMoves = viewer.mouseMoves;
    const QPointingDevice pen("Test pen", 123, QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen, QInputDevice::Capability::Position, 1, 3);
    for (int i = 0; i < 1000; ++i) {
        QMouseEvent event(QEvent::MouseMove, QPointF(25, 25), QPointF(25, 25), QPointF(25, 25),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier, Qt::MouseEventSynthesizedByQt, &pen);
        QApplication::sendEvent(&viewer, &event);
    }
    if (!check(viewer.mouseMoves == firstMoves + 1000,
               "Diagnostics must not duplicate mouse delivery"))
        return 3;
    QTabletEvent tablet(QEvent::TabletMove, &pen, QPointF(25, 25), QPointF(25, 25),
        0.5, 0, 0, 0, 0, 0, Qt::NoModifier, Qt::NoButton, Qt::LeftButton);
    QApplication::sendEvent(&viewer, &tablet);
    if (!check(viewer.tabletMoves == 1 && !tablet.isAccepted(),
               "Diagnostics must neither suppress delivery nor accept tablet events")) {
        std::fprintf(stderr, "Delivered tablet moves=%d accepted=%d\n", viewer.tabletMoves, tablet.isAccepted());
        return 3;
    }
    for (auto *target : {&navigator, &unrelated}) {
        QMouseEvent event(QEvent::MouseMove, QPointF(15, 15), QPointF(15, 15),
                           Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(target, &event);
    }
    {
        const InputDiagnostics::Scope pan(InputDiagnostics::Section::ViewerPan);
        const InputDiagnostics::Scope zoom(InputDiagnostics::Section::ViewerZoom);
        QThread::msleep(2);
    }
    QTimer::singleShot(110, []() { QThread::msleep(170); });
    QTimer::singleShot(1250, app.get(), &QCoreApplication::quit);
    app->exec();
    viewer.hide();
    const int registered = messages.filter("target=viewer ").size();
    QStringList reports;
    for (const QString &message : std::as_const(messages))
        if (message.startsWith("[input-diag] t="))
            reports.append(message);
    qInstallMessageHandler(oldHandler);
    if (!expected) {
        if (!check(messages.isEmpty(), "Normal runs must produce no diagnostic messages"))
            return 4;
    } else {
        if (!check(registered == 1 && reports.size() >= 2 && reports.size() <= 3,
                   "Summaries must be periodic plus final, not per movement or repeated registration"))
            return 5;
        const QString joined = reports.join('\n');
        if (!check(joined.contains("source[native,system,qt,app]=0,0,1000,0")
                   && joined.contains("device[mouse,pen,other]=0,1000,0")
                   && joined.contains("tablet_moves=1") && joined.contains("same_pixel=999")
                   && joined.contains("navigator{mouse_moves=1")
                   && joined.contains("viewer_pan{calls=1") && joined.contains("viewer_zoom{calls=1")
                   && joined.contains("final=1") && !joined.contains("nan", Qt::CaseInsensitive),
                   "Reports must distinguish devices, surfaces, nested timings, and idle intervals")) {
            std::fprintf(stderr, "%s\n", qPrintable(joined));
            return 6;
        }
        for (const auto &report : reports)
            std::fprintf(stdout, "%s\n", qPrintable(report));
    }
    std::fprintf(stdout, "Input diagnostics checks passed (enabled=%d).\n", expected ? 1 : 0);
    return 0;
}
