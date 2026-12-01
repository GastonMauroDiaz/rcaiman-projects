// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 GASTON MAURO DIAZ

#include "measurementradiuscontrol.h"
#include "pointlayer.h"
#include "imageviewer.h"
#include "imagelayer.h"

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSlider>

#include <cmath>
#include <limits>

namespace {
constexpr double MinimumRadius = 0.01;
constexpr int SliderSteps = 1000;
constexpr double SliderGamma = 2.5;
}

MeasurementRadiusControl::MeasurementRadiusControl(QWidget *parent)
    : QWidget(parent), m_slider(new QSlider(Qt::Horizontal, this)),
      m_spin(new QDoubleSpinBox(this))
{
    setObjectName("measurementRadiusControl");
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 0, 0, 0);
    layout->setSpacing(4);
    layout->setAlignment(Qt::AlignLeft);
    m_slider->setObjectName("measurementRadiusSlider");
    m_slider->setAccessibleName("Measurement radius");
    m_slider->setRange(0, SliderSteps);
    m_slider->setPageStep(50);
    m_slider->setFixedWidth(96);
    m_spin->setObjectName("measurementRadiusSpin");
    m_spin->setAccessibleName("Measurement radius in pixels");
    m_spin->setDecimals(2);
    m_spin->setRange(MinimumRadius, std::numeric_limits<double>::max());
    m_spin->setSingleStep(1.0);
    m_spin->setPrefix("Radius: ");
    m_spin->setSuffix(" px");
    m_spin->setKeyboardTracking(false);
    m_spin->setFixedWidth(m_spin->fontMetrics().horizontalAdvance(
        QStringLiteral("Radius: 999999.99 px")) + 34);
    layout->addWidget(m_slider);
    layout->addWidget(m_spin);

    connect(m_slider, &QSlider::valueChanged, this, [this](int value) {
        const double t = static_cast<double>(value) / SliderSteps;
        applyRadius(MinimumRadius + (m_sliderMaximum - MinimumRadius) * std::pow(t, SliderGamma));
    });
    connect(m_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &MeasurementRadiusControl::applyRadius);
    refresh();
}

void MeasurementRadiusControl::setViewer(ImageViewer *viewer)
{
    if (m_viewer != viewer) {
        for (const auto &connection : m_connections)
            disconnect(connection);
        m_connections.clear();
        m_viewer = viewer;
        m_reference.clear();
        m_rangeInitialized = false;
        if (viewer) {
            m_connections.append(connect(viewer, &ImageViewer::measurementChanged,
                                         this, &MeasurementRadiusControl::refresh));
            m_connections.append(connect(viewer, &ImageViewer::coordinateReferenceImageChanged,
                                         this, &MeasurementRadiusControl::refresh));
            m_connections.append(connect(viewer, &ImageViewer::coordinateReferenceImagesChanged,
                                         this, &MeasurementRadiusControl::refresh));
            m_connections.append(connect(viewer, &QObject::destroyed, this, [this]() {
                setViewer(nullptr);
            }));
        }
    }
    refresh();
}

void MeasurementRadiusControl::applyRadius(double radius)
{
    if (m_viewer)
        m_viewer->setMeasurementRadius(radius);
    refresh();
}

void MeasurementRadiusControl::refresh()
{
    const QSignalBlocker sliderBlocker(m_slider);
    const QSignalBlocker spinBlocker(m_spin);
    ImageViewer *viewer = m_viewer.data();
    ImageLayer *reference = viewer ? viewer->coordinateReferenceImage() : nullptr;
    if (m_reference != reference || !viewer || !viewer->measurementVisible()) {
        m_reference = reference;
        m_rangeInitialized = false;
    }
    const MeasurementCircle circle = viewer ? viewer->measurementCircumcircle() : MeasurementCircle();
    if (!m_rangeInitialized) {
        const double diagonal = reference
            ? std::hypot(reference->rasterData().width(), reference->rasterData().height()) : 0.0;
        const double fallback = circle.valid
            ? circle.radius * (circle.radius < std::numeric_limits<double>::max() / 2 ? 2 : 1)
            : 1.0;
        m_sliderMaximum = qMax(MinimumRadius * 2, diagonal > 0 ? diagonal : fallback);
        m_rangeInitialized = diagonal > 0 || circle.valid;
    }
    // Keep an expanded range stable while shrinking, so dragging cannot move
    // its own target or jump when the slider is released.
    if (circle.valid)
        m_sliderMaximum = qMax(m_sliderMaximum, circle.radius);
    if (circle.valid) {
        m_spin->setSpecialValueText({});
        m_spin->setValue(circle.radius);
        const double t = qBound(0.0, (circle.radius - MinimumRadius)
                                / (m_sliderMaximum - MinimumRadius), 1.0);
        m_slider->setValue(qRound(SliderSteps * std::pow(t, 1.0 / SliderGamma)));
    } else {
        m_spin->setSpecialValueText("Radius: -");
        m_spin->setValue(MinimumRadius);
        m_slider->setValue(0);
    }
    const bool enabled = viewer && viewer->measureDistanceEnabled() && viewer->canScaleMeasurement();
    m_slider->setEnabled(enabled);
    m_spin->setEnabled(enabled);
    QString tooltip;
    if (!viewer || !viewer->measurementVisible())
        tooltip = "Create a measurement triangle to adjust its radius.";
    else if (!viewer->measurementTranslationAllowed())
        tooltip = "Unlock all three vertices to scale around the circle center O.";
    else if (!circle.valid)
        tooltip = "Radius unavailable: vertices are aligned or coincident.";
    else
        tooltip = "Scale the triangle uniformly around the fixed circle center O.\n"
                  "Radius is in image pixels, independently of viewer zoom.\n"
                  "Enter a larger radius to extend the slider range.";
    setToolTip(tooltip);
    m_slider->setToolTip(tooltip);
    m_spin->setToolTip(tooltip);
}
