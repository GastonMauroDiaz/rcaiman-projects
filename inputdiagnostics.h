// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef INPUTDIAGNOSTICS_H
#define INPUTDIAGNOSTICS_H

#include <QElapsedTimer>
#include <memory>

class QApplication;
class QWidget;

namespace InputDiagnostics {
enum class Surface { Viewer, Navigator };
enum class Section {
    ViewerMove, ViewerPan, ViewerZoom, ViewerPaint,
    NavigatorMove, NavigatorPan, NavigatorZoom, NavigatorPaint, NavigatorCursor,
    Coordinates, Properties, Count
};

std::unique_ptr<QApplication> createApplication(int &argc, char **argv);
bool enabled();
void watch(QWidget *widget, Surface surface);

class Scope
{
public:
    explicit Scope(Section section);
    ~Scope();
    Scope(const Scope &) = delete;
    Scope &operator=(const Scope &) = delete;

private:
    void *m_state = nullptr;
    Section m_section;
    QElapsedTimer m_timer;
};
}

#endif // INPUTDIAGNOSTICS_H
