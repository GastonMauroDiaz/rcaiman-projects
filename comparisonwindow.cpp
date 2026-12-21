// SPDX-License-Identifier: GPL-3.0-or-later

#include "comparisonwindow.h"
#include "imagelayer.h"
#include "imageviewer.h"
#include "layermanager.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QGraphicsPixmapItem>
#include <QMoveEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

class ComparisonWindow::Canvas : public QWidget
{
public:
    explicit Canvas(ComparisonWindow *owner) : QWidget(owner), m_owner(owner)
    {
        setObjectName("ComparisonCanvas");
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        m_owner->paintComparison(painter);
    }

private:
    ComparisonWindow *m_owner;
};

ComparisonWindow::ComparisonWindow(QWidget *parent)
    : QWidget(parent, Qt::Tool)
{
    setObjectName("ComparisonWindow");
    setWindowTitle("Comparison window");
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setMinimumSize(180, 160);
    resize(360, 320);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_imageCombo = new QComboBox(this);
    m_imageCombo->setObjectName("ComparisonImage");
    m_imageCombo->setAccessibleName("Comparison image");
    m_imageCombo->setToolTip("Comparison image");
    m_imageCombo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    layout->addWidget(m_imageCombo);
    m_canvas = new Canvas(this);
    layout->addWidget(m_canvas, 1);
    connect(m_imageCombo, &QComboBox::currentIndexChanged,
            this, &ComparisonWindow::selectImage);
    updateImages();
}

ComparisonWindow::~ComparisonWindow()
{
    for (const auto &widget : std::as_const(m_geometryWidgets)) {
        if (widget)
            widget->removeEventFilter(this);
    }
}

void ComparisonWindow::setViewer(ImageViewer *viewer)
{
    if (m_viewer == viewer)
        return;
    for (const auto &connection : std::as_const(m_viewerConnections))
        disconnect(connection);
    m_viewerConnections.clear();
    m_viewer = viewer;
    m_image.clear();
    watchViewerGeometry();
    if (viewer) {
        m_viewerConnections.append(connect(viewer, &ImageViewer::viewChanged,
            m_canvas, qOverload<>(&QWidget::update)));
        m_viewerConnections.append(connect(viewer, &ImageViewer::coordinateReferenceImagesChanged,
            this, &ComparisonWindow::updateImages));
        m_viewerConnections.append(connect(viewer, &QObject::destroyed, this, [this]() {
            m_viewer.clear();
            watchViewerGeometry();
            updateImages();
        }));
    }
    updateImages();
}

void ComparisonWindow::watchViewerGeometry()
{
    for (const auto &widget : std::as_const(m_geometryWidgets)) {
        if (widget)
            widget->removeEventFilter(this);
    }
    m_geometryWidgets.clear();
    for (QWidget *widget = m_viewer ? m_viewer->viewport() : nullptr;
         widget; widget = widget->parentWidget()) {
        widget->installEventFilter(this);
        m_geometryWidgets.append(widget);
    }
    m_canvas->update();
}

void ComparisonWindow::updateImages()
{
    for (const auto &connection : std::as_const(m_nameConnections))
        disconnect(connection);
    m_nameConnections.clear();
    const QSignalBlocker blocker(m_imageCombo);
    const int oldIndex = m_imageCombo->currentIndex();
    QPointer<ImageLayer> selected = m_image;
    m_imageCombo->clear();
    m_images.clear();
    if (m_viewer) {
        for (auto *image : m_viewer->imageLayers()) {
            m_images.append(image);
            m_imageCombo->addItem(m_viewer->layerManager()->displayName(image));
            m_imageCombo->setItemData(m_images.size() - 1, image->sourcePath(), Qt::ToolTipRole);
            m_nameConnections.append(connect(image, &Layer::nameChanged,
                this, &ComparisonWindow::updateImages));
        }
        if (!selected) {
            selected = qobject_cast<ImageLayer*>(m_viewer->layerManager()->activeLayer());
            if (!selected)
                selected = m_viewer->coordinateReferenceImage();
        }
    }
    int index = m_images.indexOf(selected);
    if (index < 0 && !m_images.isEmpty())
        index = qBound(0, oldIndex, m_images.size() - 1);
    if (m_images.isEmpty())
        m_imageCombo->addItem("No images");
    m_imageCombo->setEnabled(!m_images.isEmpty());
    m_imageCombo->setCurrentIndex(m_images.isEmpty() ? 0 : index);
    selectImage(index);
}

void ComparisonWindow::selectImage(int index)
{
    for (const auto &connection : std::as_const(m_imageConnections))
        disconnect(connection);
    m_imageConnections.clear();
    m_image = index >= 0 && index < m_images.size() ? m_images.at(index) : nullptr;
    if (m_image) {
        m_imageConnections.append(connect(m_image, &ImageLayer::renderedImageChanged,
            m_canvas, qOverload<>(&QWidget::update)));
        m_imageConnections.append(connect(m_image, &QObject::destroyed, this, [this]() {
            m_image.clear();
            m_canvas->update();
        }));
    }
    m_canvas->update();
}

void ComparisonWindow::paintComparison(QPainter &painter)
{
    painter.fillRect(m_canvas->rect(), Qt::white);
    const auto *item = m_image ? m_image->pixmapItem() : nullptr;
    if (!m_viewer || !m_viewer->isVisible() || !item)
        return;
    const QPoint offset = m_viewer->viewport()->mapToGlobal(QPoint())
        - m_canvas->mapToGlobal(QPoint());
    painter.setClipRect(m_viewer->exposedViewportRect().translated(offset));
    painter.setRenderHints(m_viewer->renderHints());
    painter.setWorldTransform(item->sceneTransform() * m_viewer->viewportTransform()
        * QTransform::fromTranslate(offset.x(), offset.y()));
    painter.drawPixmap(item->offset(), item->pixmap());
}

void ComparisonWindow::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    // Keep the screen-anchored crop current during native window dragging.
    if (m_canvas)
        m_canvas->repaint();
}

void ComparisonWindow::closeEvent(QCloseEvent *event)
{
    QWidget::closeEvent(event);
    if (event->isAccepted())
        emit closed();
}

bool ComparisonWindow::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::WindowStateChange:
        m_canvas->update();
        break;
    case QEvent::ParentChange:
        QTimer::singleShot(0, this, &ComparisonWindow::watchViewerGeometry);
        m_canvas->update();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}
