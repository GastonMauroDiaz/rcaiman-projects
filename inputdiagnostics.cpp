// SPDX-License-Identifier: GPL-3.0-or-later

#include "inputdiagnostics.h"

#include <QApplication>
#include <QDebug>
#include <QHash>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QStringList>
#include <QTabletEvent>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cstring>

namespace InputDiagnostics {
namespace {
struct Timing {
    quint64 calls = 0;
    qint64 total = 0;
    qint64 maximum = 0;
};

struct InputCounts {
    quint64 mouseMoves = 0;
    quint64 mouseHover = 0;
    quint64 repeatedPixel = 0;
    quint64 mousePress = 0;
    quint64 mouseRelease = 0;
    std::array<quint64, 4> mouseSources{};
    std::array<quint64, 3> mouseDevices{};
    quint64 tabletMoves = 0;
    quint64 tabletHover = 0;
    quint64 tabletPress = 0;
    quint64 tabletRelease = 0;
    quint64 wheel = 0;
};

struct Target {
    Surface surface;
    QPoint lastMousePixel;
    bool hasMousePixel = false;
};

class State;
State *activeState = nullptr;

QString number(double value) { return QString::number(value, 'f', 2); }
const char *surfaceName(Surface surface)
{
    return surface == Surface::Viewer ? "viewer" : "navigator";
}

class State : public QObject
{
public:
    explicit State(QApplication *app) : QObject(app)
    {
        activeState = this;
        m_lifetime.start();
        m_interval.start();
        m_heartbeat.start();
        m_reportTimer.setInterval(1000);
        m_reportTimer.setTimerType(Qt::PreciseTimer);
        connect(&m_reportTimer, &QTimer::timeout, this, [this]() { report(false); });
        m_heartbeatTimer.setInterval(100);
        m_heartbeatTimer.setTimerType(Qt::PreciseTimer);
        connect(&m_heartbeatTimer, &QTimer::timeout, this, [this]() {
            m_lateMaximum = std::max(m_lateMaximum, m_heartbeat.nsecsElapsed() - 100000000);
            m_heartbeat.restart();
        });
        connect(app, &QCoreApplication::aboutToQuit, this, [this]() {
            m_reportTimer.stop();
            m_heartbeatTimer.stop();
            report(true);
        });
        m_reportTimer.start();
        m_heartbeatTimer.start();
        qInfo().noquote() << "[input-diag] enabled; summaries every 1 s; no interaction changes; no files recorded";
        qInfo().noquote() << "[input-diag] timings are elapsed wall time, nested and NOT additive; mouse and tablet counts are separate delivery streams, not distinct actions; Qt device labels may reflect driver emulation";
    }

    ~State() override { activeState = nullptr; }

    void watchWidget(QWidget *widget, Surface surface)
    {
        if (!widget || m_targets.contains(widget))
            return;
        m_targets.insert(widget, Target{surface, {}, false});
        connect(widget, &QObject::destroyed, this, [this, widget]() { m_targets.remove(widget); });
        qInfo().noquote() << QStringLiteral("[input-diag] target=%1 initial_mouse_tracking=%2 initial_tablet_tracking=%3")
            .arg(QLatin1String(surfaceName(surface)))
            .arg(widget->hasMouseTracking()).arg(widget->hasTabletTracking());
    }

    void observe(QObject *receiver, QEvent *event)
    {
        switch (event->type()) {
        case QEvent::MouseMove:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::TabletMove:
        case QEvent::TabletPress:
        case QEvent::TabletRelease:
        case QEvent::Wheel:
            break;
        default:
            return;
        }
        auto target = m_targets.find(receiver);
        if (target == m_targets.end())
            return;
        auto &counts = m_input[static_cast<size_t>(target->surface)];
        switch (event->type()) {
        case QEvent::MouseMove: {
            const auto *mouse = static_cast<QMouseEvent*>(event);
            ++counts.mouseMoves;
            if (mouse->buttons() == Qt::NoButton)
                ++counts.mouseHover;
            const QPoint pixel = mouse->position().toPoint();
            if (target->hasMousePixel && target->lastMousePixel == pixel)
                ++counts.repeatedPixel;
            target->lastMousePixel = pixel;
            target->hasMousePixel = true;
            const int source = static_cast<int>(mouse->source());
            if (source >= 0 && source < 4)
                ++counts.mouseSources[static_cast<size_t>(source)];
            const auto *device = mouse->pointingDevice();
            const auto type = device ? device->type() : QInputDevice::DeviceType::Unknown;
            const int group = type == QInputDevice::DeviceType::Mouse ? 0
                : type == QInputDevice::DeviceType::Stylus
                    || type == QInputDevice::DeviceType::Airbrush ? 1 : 2;
            ++counts.mouseDevices[static_cast<size_t>(group)];
            break;
        }
        case QEvent::MouseButtonPress: ++counts.mousePress; break;
        case QEvent::MouseButtonRelease: ++counts.mouseRelease; break;
        case QEvent::TabletMove:
            ++counts.tabletMoves;
            if (static_cast<QTabletEvent*>(event)->buttons() == Qt::NoButton)
                ++counts.tabletHover;
            break;
        case QEvent::TabletPress: ++counts.tabletPress; break;
        case QEvent::TabletRelease: ++counts.tabletRelease; break;
        case QEvent::Wheel: ++counts.wheel; break;
        default: break;
        }
    }

    void record(Section section, qint64 elapsed)
    {
        auto &timing = m_work[static_cast<size_t>(section)];
        ++timing.calls;
        timing.total += elapsed;
        timing.maximum = std::max(timing.maximum, elapsed);
    }

private:
    void report(bool final)
    {
        const double milliseconds = m_interval.nsecsElapsed() / 1000000.0;
        const double seconds = std::max(milliseconds / 1000.0, 0.000001);
        const double late = std::max<qint64>(m_lateMaximum,
            m_heartbeat.nsecsElapsed() - 100000000) / 1000000.0;
        QStringList parts;
        parts << QStringLiteral("[input-diag] t=%1s window_ms=%2 final=%3 ui_late_max_ms=%4")
            .arg(number(m_lifetime.nsecsElapsed() / 1000000000.0), number(milliseconds))
            .arg(final ? 1 : 0).arg(number(std::max(0.0, late)));
        for (size_t i = 0; i < m_input.size(); ++i) {
            const auto &c = m_input[i];
            parts << QStringLiteral("%1{mouse_moves=%2 rate=%3/s hover=%4 same_pixel=%5 press=%6 release=%7 "
                "source[native,system,qt,app]=%8,%9,%10,%11 device[mouse,pen,other]=%12,%13,%14 "
                "tablet_moves=%15 rate=%16/s hover=%17 press=%18 release=%19 wheel=%20}")
                .arg(QLatin1String(surfaceName(static_cast<Surface>(i))))
                .arg(c.mouseMoves).arg(number(c.mouseMoves / seconds)).arg(c.mouseHover)
                .arg(c.repeatedPixel).arg(c.mousePress).arg(c.mouseRelease)
                .arg(c.mouseSources[0]).arg(c.mouseSources[1]).arg(c.mouseSources[2]).arg(c.mouseSources[3])
                .arg(c.mouseDevices[0]).arg(c.mouseDevices[1]).arg(c.mouseDevices[2])
                .arg(c.tabletMoves).arg(number(c.tabletMoves / seconds)).arg(c.tabletHover)
                .arg(c.tabletPress).arg(c.tabletRelease).arg(c.wheel);
        }
        const char *names[] = {"viewer_move", "viewer_pan", "viewer_zoom", "viewer_paint",
            "navigator_move", "navigator_pan", "navigator_zoom", "navigator_paint",
            "navigator_cursor", "coordinates", "properties"};
        for (size_t i = 0; i < m_work.size(); ++i) {
            const auto &timing = m_work[i];
            parts << QStringLiteral("%1{calls=%2 total_ms=%3 avg_ms=%4 max_ms=%5}")
                .arg(QLatin1String(names[i])).arg(timing.calls)
                .arg(number(timing.total / 1000000.0))
                .arg(number(timing.calls ? timing.total / (1000000.0 * timing.calls) : 0.0))
                .arg(number(timing.maximum / 1000000.0));
        }
        // Reset before logging: output work belongs to the following interval.
        m_input = {};
        m_work = {};
        m_lateMaximum = 0;
        m_interval.restart();
        qInfo().noquote() << parts.join(QLatin1String(" | "));
    }

    QHash<QObject*, Target> m_targets;
    std::array<InputCounts, 2> m_input{};
    std::array<Timing, static_cast<size_t>(Section::Count)> m_work{};
    QElapsedTimer m_lifetime;
    QElapsedTimer m_interval;
    QElapsedTimer m_heartbeat;
    QTimer m_reportTimer;
    QTimer m_heartbeatTimer;
    qint64 m_lateMaximum = 0;
};

class DiagnosticApplication : public QApplication
{
public:
    DiagnosticApplication(int &argc, char **argv) : QApplication(argc, argv)
    {
        m_state = new State(this);
    }
    bool notify(QObject *receiver, QEvent *event) override
    {
        if (m_state)
            m_state->observe(receiver, event);
        return QApplication::notify(receiver, event);
    }
    ~DiagnosticApplication() override
    {
        State *state = m_state;
        m_state = nullptr;
        delete state;
    }

private:
    State *m_state = nullptr;
};
}

std::unique_ptr<QApplication> createApplication(int &argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--input-diagnostics") == 0) {
            qputenv("QT_FORCE_STDERR_LOGGING", "1");
            return std::make_unique<DiagnosticApplication>(argc, argv);
        }
    }
    return std::make_unique<QApplication>(argc, argv);
}

bool enabled() { return activeState != nullptr; }

void watch(QWidget *widget, Surface surface)
{
    if (activeState)
        activeState->watchWidget(widget, surface);
}

Scope::Scope(Section section) : m_state(activeState), m_section(section)
{
    if (m_state)
        m_timer.start();
}

Scope::~Scope()
{
    if (m_state && m_state == activeState)
        activeState->record(m_section, m_timer.nsecsElapsed());
}
}
