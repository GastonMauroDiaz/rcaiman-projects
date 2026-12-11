// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NAVIGATORWINDOW_H
#define NAVIGATORWINDOW_H

#include <QMetaObject>
#include <QPixmap>
#include <QPointer>
#include <QPolygonF>
#include <QTransform>
#include <QWidget>

class ImageLayer;
class ImageViewer;
class PointLayer;

class NavigatorWindow : public QWidget
{
    Q_OBJECT

public:
    explicit NavigatorWindow(QWidget *parent = nullptr);
    void setViewer(ImageViewer *viewer);
    void setPointLayer(PointLayer *layer);

signals:
    void closed();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;

private:
    enum class DragMode { None, Pan, Resize };
    void bindReference();
    void refreshImage();
    void updateTitle();
    void invalidatePointOverlay();
    void refreshPointOverlay();
    QRectF imageRect() const;
    QPolygonF footprint() const;
    QPolygonF fullFootprint() const;
    QVector<QRectF> resizeHandles() const;
    int resizeHandleAt(const QPointF &position) const;
    bool footprintContains(const QPointF &position) const;
    void updateInteractionCursor();
    void stopDrag();
    void dragTo(const QPointF &position);

    QPointer<ImageViewer> m_viewer;
    QPointer<ImageLayer> m_reference;
    QPointer<PointLayer> m_pointLayer;
    QList<QMetaObject::Connection> m_viewerConnections;
    QList<QMetaObject::Connection> m_referenceConnections;
    QList<QMetaObject::Connection> m_pointConnections;
    QPixmap m_thumbnail;
    QPixmap m_pointOverlay;
    QSizeF m_overlayImageSize;
    QTransform m_overlayReferenceTransform;
    bool m_pointsDirty = true;
    QSizeF m_imageSize;
    qint64 m_imageCacheKey = 0;
    QSize m_thumbnailPixels;
    qreal m_thumbnailDpr = 1;
    DragMode m_dragMode = DragMode::None;
    bool m_dragMoved = false;
    bool m_applyingViewChange = false;
    QPointF m_mousePosition = QPointF(-1, -1);
    QPointF m_dragOrigin;
    QPointF m_dragCenter;
    QPointF m_resizeVector;
    QPointF m_resizeCenter;
    double m_resizeZoom = 100;
    double m_appliedResizeZoom = 100;
    int m_resizeHandle = -1;
};

#endif // NAVIGATORWINDOW_H
