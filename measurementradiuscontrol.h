// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 GASTON MAURO DIAZ

#ifndef MEASUREMENTRADIUSCONTROL_H
#define MEASUREMENTRADIUSCONTROL_H

#include <QList>
#include <QPointer>
#include <QWidget>

class ImageLayer;
class ImageViewer;
class QDoubleSpinBox;
class QSlider;

class MeasurementRadiusControl : public QWidget
{
    Q_OBJECT

public:
    explicit MeasurementRadiusControl(QWidget *parent = nullptr);
    void setViewer(ImageViewer *viewer);

private:
    void refresh();
    void applyRadius(double radius);
    QPointer<ImageViewer> m_viewer;
    QPointer<ImageLayer> m_reference;
    QList<QMetaObject::Connection> m_connections;
    QSlider *m_slider;
    QDoubleSpinBox *m_spin;
    double m_sliderMaximum = 1.0;
    bool m_rangeInitialized = false;
};

#endif
