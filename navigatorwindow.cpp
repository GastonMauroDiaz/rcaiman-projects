// SPDX-License-Identifier: GPL-3.0-or-later

#include "navigatorwindow.h"
#include "inputdiagnostics.h"
#include "imagelayer.h"
#include "imageviewer.h"
#include "layermanager.h"
#include "pointlayer.h"

#include <QCloseEvent>
#include <QGraphicsPixmapItem>
#include <QGuiApplication>
#include <QHideEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <limits>
#include <cmath>

NavigatorWindow::NavigatorWindow(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::WindowDoesNotAcceptFocus)
{
    setObjectName("NavigatorWindow");
    setWindowTitle("Navigator");
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    InputDiagnostics::watch(this, InputDiagnostics::Surface::Navigator);
    setMinimumSize(160, 140);
    resize(320, 280);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
                if (state != Qt::ApplicationActive)
                    stopDrag();
            });
}

void NavigatorWindow::setViewer(ImageViewer *viewer)
{
    if (m_viewer == viewer)
        return;
    stopDrag();
    setPointLayer(nullptr);
    for (const auto &connection : std::as_const(m_viewerConnections))
        disconnect(connection);
    m_viewerConnections.clear();
    m_viewer = viewer;
    if (viewer) {
        m_viewerConnections.append(connect(viewer, &ImageViewer::viewChanged, this, [this]() {
            if (!m_applyingViewChange) {
                bool ownResize = false;
                if (m_dragMode == DragMode::Resize && m_reference && m_reference->pixmapItem()) {
                    const auto *item = m_reference->pixmapItem();
                    const QPointF center = item->mapToScene(
                        m_viewer->visibleReferenceImagePolygon().boundingRect().center()
                        + item->boundingRect().topLeft());
                    ownResize = qFuzzyCompare(m_viewer->zoomPercent(), m_appliedResizeZoom);
                    // Scrollbar layout can finish after the zoom call returns.
                    if (ownResize && QLineF(center, m_resizeCenter).length()
                            > 1.0 / (m_appliedResizeZoom / 100.0)) {
                        const QScopedValueRollback<bool> guard(m_applyingViewChange, true);
                        m_viewer->zoomReferenceImageAtCenter(m_appliedResizeZoom, m_resizeCenter);
                        m_appliedResizeZoom = m_viewer->zoomPercent();
                    }
                }
                if (!ownResize)
                    stopDrag();
            }
            updateInteractionCursor();
            update();
        }));
        m_viewerConnections.append(connect(viewer, &ImageViewer::coordinateReferenceImageChanged,
            this, &NavigatorWindow::bindReference));
        m_viewerConnections.append(connect(viewer, &ImageViewer::coordinateReferenceImagesChanged,
            this, &NavigatorWindow::bindReference));
        m_viewerConnections.append(connect(viewer, &QObject::destroyed, this, [this]() {
            m_viewer.clear();
            bindReference();
        }));
    }
    bindReference();
}

void NavigatorWindow::bindReference()
{
    stopDrag();
    for (const auto &connection : std::as_const(m_referenceConnections))
        disconnect(connection);
    m_referenceConnections.clear();
    m_reference = m_viewer ? m_viewer->coordinateReferenceImage() : nullptr;
    m_imageCacheKey = 0;
    if (m_reference) {
        m_referenceConnections.append(connect(m_reference, &ImageLayer::renderedImageChanged,
            this, &NavigatorWindow::refreshImage));
        m_referenceConnections.append(connect(m_reference, &Layer::nameChanged,
            this, &NavigatorWindow::refreshImage));
        m_referenceConnections.append(connect(m_reference, &QObject::destroyed, this, [this]() {
            m_reference.clear();
            refreshImage();
        }));
    }
    refreshImage();
}

QRectF NavigatorWindow::imageRect() const
{
    if (m_imageSize.isEmpty())
        return {};
    const QRectF area = QRectF(contentsRect()).adjusted(10, 10, -10, -10);
    const QSizeF size = m_imageSize.scaled(area.size(), Qt::KeepAspectRatio);
    return QRectF(area.center() - QPointF(size.width() / 2, size.height() / 2), size);
}

void NavigatorWindow::refreshImage()
{
    stopDrag();
    const auto *item = m_reference ? m_reference->pixmapItem() : nullptr;
    const QPixmap source = item ? item->pixmap() : QPixmap();
    if (source.isNull()) {
        m_thumbnail = {};
        m_imageSize = {};
        m_imageCacheKey = 0;
    } else {
        m_imageSize = item->boundingRect().size();
        const qreal dpr = devicePixelRatioF();
        const QSize pixels = (imageRect().size() * dpr).toSize().expandedTo(QSize(1, 1));
        if (source.cacheKey() != m_imageCacheKey || pixels != m_thumbnailPixels
            || dpr != m_thumbnailDpr) {
            m_thumbnail = source.scaled(pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            m_thumbnail.setDevicePixelRatio(dpr);
            m_imageCacheKey = source.cacheKey();
            m_thumbnailPixels = pixels;
            m_thumbnailDpr = dpr;
        }
    }
    refreshPointOverlay();
    updateTitle();
    updateInteractionCursor();
    update();
}

void NavigatorWindow::setPointLayer(PointLayer *layer)
{
    if (layer && (!m_viewer || m_viewer->layerManager()->indexOf(layer) < 0))
        layer = nullptr;
    if (m_pointLayer == layer)
        return;
    for (const auto &connection : std::as_const(m_pointConnections))
        disconnect(connection);
    m_pointConnections.clear();
    m_pointLayer = layer;
    if (layer) {
        m_pointConnections.append(connect(layer, &Layer::styleChanged,
            this, &NavigatorWindow::invalidatePointOverlay));
        m_pointConnections.append(connect(layer, &Layer::nameChanged,
            this, &NavigatorWindow::invalidatePointOverlay));
        m_pointConnections.append(connect(layer, &PointLayer::collectionChanged,
            this, &NavigatorWindow::invalidatePointOverlay));
        m_pointConnections.append(connect(layer, &PointLayer::selectionChanged,
            this, &NavigatorWindow::invalidatePointOverlay));
        m_pointConnections.append(connect(layer, &PointLayer::editStateChanged,
            this, &NavigatorWindow::invalidatePointOverlay));
        m_pointConnections.append(connect(layer, &QObject::destroyed, this, [this]() {
            m_pointLayer.clear();
            invalidatePointOverlay();
        }));
    }
    invalidatePointOverlay();
}

void NavigatorWindow::updateTitle()
{
    QString title = m_reference
        ? QStringLiteral("Navigator - %1").arg(m_reference->name()) : QStringLiteral("Navigator");
    if (m_reference && m_pointLayer)
        title += QStringLiteral(" - %1").arg(m_pointLayer->name());
    setWindowTitle(title);
}

void NavigatorWindow::invalidatePointOverlay()
{
    m_pointsDirty = true;
    refreshPointOverlay();
    updateTitle();
    update();
}

void NavigatorWindow::refreshPointOverlay()
{
    const auto *reference = m_reference ? m_reference->pixmapItem() : nullptr;
    if (!m_pointLayer || !m_viewer || !reference || m_imageSize.isEmpty()
        || m_pointLayer->usesAggregateRendering()
        || m_viewer->layerManager()->indexOf(m_pointLayer) < 0) {
        m_pointOverlay = {};
        return;
    }
    const qreal dpr = devicePixelRatioF();
    const QSize pixels = (QSizeF(size()) * dpr).toSize();
    if (!m_pointsDirty && m_pointOverlay.size() == pixels
        && m_pointOverlay.devicePixelRatio() == dpr && m_overlayImageSize == m_imageSize
        && m_overlayReferenceTransform == reference->sceneTransform())
        return;
    m_pointOverlay = QPixmap(pixels);
    m_pointOverlay.setDevicePixelRatio(dpr);
    m_pointOverlay.fill(Qt::transparent);
    QPainter painter(&m_pointOverlay);
    const QRectF target = imageRect();
    painter.setClipRect(target);
    const auto &points = m_pointLayer->collection().points();
    const auto &selected = m_pointLayer->selectedPointIndices();
    // Draw selection last, without changing which layer is active in the viewer.
    for (bool selectionPass : {false, true}) {
        for (int index = 0; index < points.size(); ++index) {
            if (selected.contains(index) != selectionPass)
                continue;
            const auto &point = points.at(index);
            if (!std::isfinite(point.x) || !std::isfinite(point.yDown))
                continue;
            const QPointF position = reference->mapFromScene(QPointF(point.x, point.yDown))
                - reference->boundingRect().topLeft();
            const QPointF projected = target.topLeft()
                + QPointF(position.x() * target.width() / m_imageSize.width(),
                          position.y() * target.height() / m_imageSize.height());
            painter.save();
            painter.translate(projected);
            m_pointLayer->paintPointSymbol(&painter, index, true);
            painter.restore();
        }
    }
    m_pointsDirty = false;
    m_overlayImageSize = m_imageSize;
    m_overlayReferenceTransform = reference->sceneTransform();
}

QPolygonF NavigatorWindow::fullFootprint() const
{
    if (!m_viewer || !m_reference || m_imageSize.isEmpty())
        return {};
    const QRectF target = imageRect();
    QPolygonF outline;
    for (const QPointF &point : m_viewer->visibleReferenceImagePolygon()) {
        outline.append(target.topLeft()
            + QPointF(point.x() * target.width() / m_imageSize.width(),
                      point.y() * target.height() / m_imageSize.height()));
    }
    return outline;
}

QPolygonF NavigatorWindow::footprint() const
{
    return fullFootprint().intersected(QPolygonF(imageRect()));
}

QVector<QRectF> NavigatorWindow::resizeHandles() const
{
    if (!m_viewer || !m_viewer->canZoomReferenceImage())
        return {};
    const QPolygonF outline = footprint();
    if (outline.isEmpty())
        return {};
    const QRectF bounds = outline.boundingRect();
    QVector<QRectF> handles;
    for (const QPointF &corner : {bounds.topLeft(), bounds.topRight(),
                                   bounds.bottomRight(), bounds.bottomLeft()}) {
        handles.append(QRectF(corner - QPointF(3, 3), QSizeF(6, 6)));
    }
    return handles;
}

int NavigatorWindow::resizeHandleAt(const QPointF &position) const
{
    const auto handles = resizeHandles();
    int nearest = -1;
    qreal distance = std::numeric_limits<qreal>::max();
    for (int i = 0; i < handles.size(); ++i) {
        const qreal candidate = QLineF(position, handles.at(i).center()).length();
        if (handles.at(i).adjusted(-3, -3, 3, 3).contains(position) && candidate < distance) {
            nearest = i;
            distance = candidate;
        }
    }
    return nearest;
}

bool NavigatorWindow::footprintContains(const QPointF &position) const
{
    if (!m_viewer || !m_viewer->canPanReferenceImage())
        return false;
    const QPolygonF outline = footprint();
    if (outline.isEmpty())
        return false;
    QPainterPath path;
    path.addPolygon(outline);
    path.closeSubpath();
    QPainterPathStroker border;
    border.setWidth(6);
    return path.contains(position) || border.createStroke(path).contains(position);
}

void NavigatorWindow::updateInteractionCursor()
{
    const InputDiagnostics::Scope timing(InputDiagnostics::Section::NavigatorCursor);
    const int handle = m_dragMode == DragMode::Resize ? m_resizeHandle : resizeHandleAt(m_mousePosition);
    if (m_dragMode == DragMode::Pan)
        setCursor(Qt::ClosedHandCursor);
    else if (handle >= 0)
        setCursor(handle % 2 == 0 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
    else
        setCursor(footprintContains(m_mousePosition) ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

void NavigatorWindow::stopDrag()
{
    m_dragMode = DragMode::None;
    m_resizeHandle = -1;
    updateInteractionCursor();
}

void NavigatorWindow::dragTo(const QPointF &position)
{
    if (m_dragMode == DragMode::None || !m_viewer || !m_reference)
        return;
    const QRectF target = imageRect();
    if (target.isEmpty() || (position == m_dragOrigin && !m_dragMoved))
        return;
    const InputDiagnostics::Scope timing(m_dragMode == DragMode::Resize
        ? InputDiagnostics::Section::NavigatorZoom : InputDiagnostics::Section::NavigatorPan);
    m_dragMoved = true;
    const QPointF delta = position - m_dragOrigin;
    const QScopedValueRollback<bool> guard(m_applyingViewChange, true);
    if (m_dragMode == DragMode::Resize) {
        const double squaredLength = QPointF::dotProduct(m_resizeVector, m_resizeVector);
        if (squaredLength <= 0) {
            stopDrag();
            return;
        }
        // Project onto the corner diagonal to scale both dimensions together.
        const double factor = qMax(m_resizeZoom / 6400.0,
            1.0 + QPointF::dotProduct(delta, m_resizeVector) / squaredLength);
        if (!m_viewer->zoomReferenceImageAtCenter(m_resizeZoom / factor, m_resizeCenter))
            stopDrag();
        else
            m_appliedResizeZoom = m_viewer->zoomPercent();
    } else {
        const QPointF center = m_dragCenter
            + QPointF(delta.x() * m_imageSize.width() / target.width(),
                      delta.y() * m_imageSize.height() / target.height());
        if (!m_viewer->panToReferenceImagePoint(center))
            stopDrag();
    }
}

void NavigatorWindow::paintEvent(QPaintEvent *)
{
    const InputDiagnostics::Scope timing(InputDiagnostics::Section::NavigatorPaint);
    QPainter painter(this);
    painter.fillRect(rect(), palette().brush(QPalette::Window));
    if (m_thumbnail.isNull() || m_imageSize.isEmpty()) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(contentsRect(), Qt::AlignCenter, "No reference image");
        return;
    }
    const QRectF target = imageRect();
    painter.drawPixmap(target, m_thumbnail, QRectF(m_thumbnail.rect()));
    refreshPointOverlay();
    if (!m_pointOverlay.isNull())
        painter.drawPixmap(QPointF(0, 0), m_pointOverlay);
    if (!m_viewer || !m_reference)
        return;
    const QPolygonF outline = footprint();
    if (outline.isEmpty())
        return;
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(target.adjusted(-2, -2, 2, 2));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(Qt::black, 4));
    painter.drawPolygon(outline);
    painter.setPen(QPen(QColor("#00c8e5"), 2));
    painter.drawPolygon(outline);
    painter.setClipping(false);
    painter.setPen(QPen(Qt::black, 1));
    painter.setBrush(QColor("#00c8e5"));
    for (const QRectF &handle : resizeHandles())
        painter.drawRect(handle);
}

void NavigatorWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    refreshImage();
}

void NavigatorWindow::closeEvent(QCloseEvent *event)
{
    stopDrag();
    QWidget::closeEvent(event);
    emit closed();
}

void NavigatorWindow::hideEvent(QHideEvent *event)
{
    stopDrag();
    QWidget::hideEvent(event);
}

void NavigatorWindow::leaveEvent(QEvent *event)
{
    if (m_dragMode == DragMode::None) {
        m_mousePosition = QPointF(-1, -1);
        updateInteractionCursor();
    }
    QWidget::leaveEvent(event);
}

void NavigatorWindow::mousePressEvent(QMouseEvent *event)
{
    m_mousePosition = event->position();
    const int handle = resizeHandleAt(m_mousePosition);
    if (event->button() == Qt::LeftButton && handle >= 0) {
        const QRectF bounds = footprint().boundingRect();
        const QPointF corners[] = {bounds.topLeft(), bounds.topRight(),
                                   bounds.bottomRight(), bounds.bottomLeft()};
        m_dragOrigin = m_mousePosition;
        m_dragMoved = false;
        m_resizeVector = corners[handle] - bounds.center();
        const auto *item = m_reference->pixmapItem();
        m_resizeCenter = item->mapToScene(
            m_viewer->visibleReferenceImagePolygon().boundingRect().center()
            + item->boundingRect().topLeft());
        m_resizeZoom = m_viewer->zoomPercent();
        m_appliedResizeZoom = m_resizeZoom;
        m_resizeHandle = handle;
        m_dragMode = DragMode::Resize;
        updateInteractionCursor();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && footprintContains(m_mousePosition)) {
        const auto *item = m_reference->pixmapItem();
        m_dragOrigin = m_mousePosition;
        m_dragMoved = false;
        m_dragCenter = item->mapFromScene(m_viewer->viewCenter()) - item->boundingRect().topLeft();
        m_dragMode = DragMode::Pan;
        updateInteractionCursor();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void NavigatorWindow::mouseMoveEvent(QMouseEvent *event)
{
    const InputDiagnostics::Scope timing(InputDiagnostics::Section::NavigatorMove);
    m_mousePosition = event->position();
    if (m_dragMode != DragMode::None && !event->buttons().testFlag(Qt::LeftButton))
        stopDrag();
    if (m_dragMode != DragMode::None) {
        dragTo(m_mousePosition);
        event->accept();
        return;
    }
    updateInteractionCursor();
    QWidget::mouseMoveEvent(event);
}

void NavigatorWindow::mouseReleaseEvent(QMouseEvent *event)
{
    m_mousePosition = event->position();
    if (m_dragMode != DragMode::None && event->button() == Qt::LeftButton) {
        dragTo(m_mousePosition);
        stopDrag();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

bool NavigatorWindow::event(QEvent *event)
{
    if (event->type() == QEvent::UngrabMouse)
        stopDrag();
    return QWidget::event(event);
}
