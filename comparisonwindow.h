// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COMPARISONWINDOW_H
#define COMPARISONWINDOW_H

#include <QMetaObject>
#include <QPointer>
#include <QWidget>

class QComboBox;
class QPainter;
class ImageLayer;
class ImageViewer;

class ComparisonWindow : public QWidget
{
    Q_OBJECT

public:
    explicit ComparisonWindow(QWidget *parent = nullptr);
    ~ComparisonWindow() override;
    void setViewer(ImageViewer *viewer);

signals:
    void closed();

protected:
    void moveEvent(QMoveEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    class Canvas;
    void updateImages();
    void selectImage(int index);
    void watchViewerGeometry();
    void paintComparison(QPainter &painter);

    QPointer<ImageViewer> m_viewer;
    QPointer<ImageLayer> m_image;
    QList<QPointer<ImageLayer>> m_images;
    QList<QMetaObject::Connection> m_viewerConnections;
    QList<QMetaObject::Connection> m_imageConnections;
    QList<QMetaObject::Connection> m_nameConnections;
    QList<QPointer<QWidget>> m_geometryWidgets;
    QComboBox *m_imageCombo = nullptr;
    Canvas *m_canvas = nullptr;
};

#endif // COMPARISONWINDOW_H
