// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewersplitter.h"

#include "pointlayer.h"
#include "imageviewer.h"
#include "layermanager.h"

class ViewerSplitter::Pane : public QWidget
{
public:
    Pane(ViewerSplitter *splitter, ImageViewer *viewer)
        : m_splitter(splitter), m_viewer(viewer)
    {
        setSizePolicy(viewer->sizePolicy());
        viewer->setParent(this);
        viewer->show();
    }

    ImageViewer *viewer() const { return m_viewer; }
    QSize sizeHint() const override { return m_viewer->sizeHint(); }
    QSize minimumSizeHint() const override { return m_viewer->minimumSizeHint(); }

    QPoint viewportOrigin() const
    {
        return m_viewer->viewport()->mapFrom(this, QPoint());
    }

    void updateCanvas()
    {
        if (m_splitter->swipeEnabled()) {
            const QRect canvas = m_splitter->contentsRect();
            // Moving the divider shifts the clip, not the viewer's position
            // relative to the splitter. Both viewers span the same canvas.
            m_viewer->setGeometry(QRect(canvas.topLeft() - pos(), canvas.size()));
            m_viewer->setSwipeClip(rect().translated(-m_viewer->pos()));
        } else {
            m_viewer->setGeometry(rect());
            m_viewer->setSwipeClip({});
        }
    }

protected:
    void resizeEvent(QResizeEvent *) override { updateCanvas(); }
    void moveEvent(QMoveEvent *) override { updateCanvas(); }

private:
    ViewerSplitter *m_splitter;
    ImageViewer *m_viewer;
};

ViewerSplitter::ViewerSplitter(QWidget *parent)
    : QSplitter(Qt::Horizontal, parent)
{
}

ViewerSplitter *ViewerSplitter::forViewer(const ImageViewer *viewer)
{
    const auto *pane = viewer ? viewer->parentWidget() : nullptr;
    return pane ? qobject_cast<ViewerSplitter*>(pane->parentWidget()) : nullptr;
}

ImageViewer *ViewerSplitter::viewerAt(int index) const
{
    auto *pane = static_cast<Pane*>(widget(index));
    return pane ? pane->viewer() : nullptr;
}

int ViewerSplitter::indexOfViewer(const ImageViewer *viewer) const
{
    return forViewer(viewer) == this ? indexOf(viewer->parentWidget()) : -1;
}

void ViewerSplitter::addViewer(ImageViewer *viewer)
{
    insertViewer(count(), viewer);
}

void ViewerSplitter::insertViewer(int index, ImageViewer *viewer)
{
    setSwipeEnabled(false);
    auto *pane = new Pane(this, viewer);
    insertWidget(index, pane);
    pane->updateCanvas();
    connect(viewer->layerManager(), &LayerManager::layersChanged, this, [this]() {
        if (m_swipeEnabled && !canSwipe())
            setSwipeEnabled(false);
    });
}

void ViewerSplitter::removeViewer(ImageViewer *viewer)
{
    const int index = indexOfViewer(viewer);
    if (index < 0)
        return;
    setSwipeEnabled(false);
    QWidget *pane = widget(index);
    pane->hide();
    pane->setParent(nullptr);
    pane->deleteLater();
}

bool ViewerSplitter::canSwipe() const
{
    return count() == 2
        && viewerAt(0)->layerManager()->layerCount() > 0
        && viewerAt(1)->layerManager()->layerCount() > 0;
}

void ViewerSplitter::setSwipeEnabled(bool enabled)
{
    if (enabled == m_swipeEnabled || (enabled && !canSwipe()))
        return;

    auto *left = static_cast<Pane*>(widget(0));
    auto *right = static_cast<Pane*>(widget(1));
    const QPointF leftAnchor = left->viewer()->mapToScene(left->viewportOrigin());
    const QPointF rightAnchor = right->viewer()->mapToScene(right->viewportOrigin());
    if (enabled) {
        left->viewer()->setSwipeCanvas(true);
        right->viewer()->setSwipeCanvas(true);
    }

    m_swipeEnabled = enabled;
    left->updateCanvas();
    right->updateCanvas();

    if (!enabled) {
        left->viewer()->setSwipeCanvas(false);
        right->viewer()->setSwipeCanvas(false);
    }
    left->viewer()->placeScenePoint(leftAnchor, left->viewportOrigin());
    right->viewer()->placeScenePoint(rightAnchor, right->viewportOrigin());
}

void ViewerSplitter::resizeEvent(QResizeEvent *event)
{
    QSplitter::resizeEvent(event);
    if (m_swipeEnabled) {
        for (int i = 0; i < count(); ++i)
            static_cast<Pane*>(widget(i))->updateCanvas();
    }
}
