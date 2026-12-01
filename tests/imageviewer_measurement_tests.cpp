// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointlayer.h"
#include "pointattributetablewindow.h"
#include "imageviewer.h"
#include "imagelayer.h"
#include "measurementradiuscontrol.h"
#include "tiffwriter.h"
#include "layer.h"
#include "layermanager.h"
#include "rasterrenderer.h"
#include "viewersplitter.h"

#include <QApplication>
#include <QDebug>
#include <QDoubleSpinBox>
#include <QFile>
#include <QGraphicsScene>
#include <QImage>
#include <QMainWindow>
#include <QPaintEvent>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QTemporaryDir>
#include <QTableView>
#include <QToolBar>

#include <cmath>
#include <cstring>
#include <limits>

namespace {
class CanvasLayer : public Layer
{
public:
    explicit CanvasLayer(QColor color = QColor(70, 70, 70))
        : Layer("Measurement test", QString()), m_color(color) {}

    const QVector<QGraphicsItem*> &buildItems(QGraphicsScene *scene) override
    {
        if (!m_itemsBuilt) {
            m_items.append(scene->addRect(QRectF(0, 0, 2000, 1500),
                QPen(Qt::NoPen), QBrush(m_color)));
            m_itemsBuilt = true;
        }
        return m_items;
    }

private:
    QColor m_color;
};

bool close(double a, double b) { return std::abs(a - b) < 1e-6; }
bool close(const QPointF &a, const QPointF &b)
{
    return QLineF(a, b).length() < 1e-6;
}

void mouse(ImageViewer &viewer, QEvent::Type type, const QPoint &pos,
           Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, QPointF(pos),
        QPointF(viewer.viewport()->mapToGlobal(pos)), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(viewer.viewport(), &event);
}

void drag(ImageViewer &viewer, const QPointF &from, const QPointF &to)
{
    const QPoint start = viewer.mapFromScene(from);
    const QPoint end = viewer.mapFromScene(to);
    mouse(viewer, QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(viewer, QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
    mouse(viewer, QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
}

void key(ImageViewer &viewer, QEvent::Type type, int keyCode)
{
    QKeyEvent event(type, keyCode, Qt::NoModifier);
    QApplication::sendEvent(viewer.viewport(), &event);
}

bool check(bool condition, const char *message)
{
    if (!condition)
        qCritical() << message;
    return condition;
}

bool attributeTableZoomChecks()
{
    QTemporaryDir directory;
    QFile csv(directory.filePath("points.csv"));
    const QByteArray content = "x,y_down\n800.5,600.5\n1200.5,900.5\n";
    if (!directory.isValid() || !csv.open(QIODevice::WriteOnly)
        || csv.write(content) != content.size())
        return false;
    csv.close();
    ImageViewer viewer;
    viewer.resize(600, 400);
    viewer.layerManager()->addLayer(new CanvasLayer);
    auto *layer = new PointLayer(csv.fileName(), viewer.scene());
    viewer.layerManager()->addLayer(layer);
    viewer.show();
    layer->selectPoint(0);
    PointAttributeTableWindow window(layer, &viewer);
    window.show();
    auto *table = window.findChild<QTableView*>();
    table->sortByColumn(1, Qt::DescendingOrder);
    QApplication::processEvents();
    viewer.setZoomPercent(150);
    viewer.centerOn(500, 500);
    const QPoint cell = table->visualRect(table->model()->index(0, 1)).center();
    for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease,
                             QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type, QPointF(cell), QPointF(table->viewport()->mapToGlobal(cell)),
                          Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier);
        QApplication::sendEvent(table->viewport(), &event);
    }
    const QPointF doubleClickCenter = viewer.viewCenter();
    const double zoom = viewer.zoomPercent();
    if (!check(layer->selectedPointIndices() == QSet<int>{1}
               && QLineF(doubleClickCenter, QPointF(1200.5, 900.5)).length() < 2,
               "Double-click must zoom to the clicked row, including sorted and pending selections"))
        return false;
    viewer.centerOn(500, 500);
    bool clicked = false;
    for (auto *button : window.findChildren<QPushButton*>()) {
        if (button->text() == "Zoom") {
            button->click();
            clicked = true;
        }
    }
    return check(clicked && close(viewer.viewCenter(), doubleClickCenter)
                 && close(viewer.zoomPercent(), zoom),
                 "Double-click and the Zoom button must use the same operation");
}

bool pointLabelPrecisionChecks()
{
    QTemporaryDir directory;
    if (!directory.isValid())
        return false;
    QFile csv(directory.filePath("labels.csv"));
    const QByteArray content = "x,y_down,decimal,small,code,note\n"
                               "0.5,0.5,12.3456789,0.001234567,123456,Plot A\n";
    if (!csv.open(QIODevice::WriteOnly) || csv.write(content) != content.size())
        return false;
    csv.close();

    QGraphicsScene scene;
    PointLayer layer(csv.fileName(), &scene);
    const auto &items = layer.buildItems(&scene);
    if (!check(items.size() == 1 && items.first()->childItems().size() == 1,
               "Expected one point and one label item"))
        return false;
    const auto *label = items.first()->childItems().first();
    const auto labelMatches = [&](const QString &field, const QString &text) {
        layer.setLabelField(field);
        QFont font;
        font.setPointSizeF(layer.style().labelSize);
        QPainterPath expected;
        expected.addText(0, 0, font, text);
        return label->isVisible() && label->shape() == expected;
    };

    return check(labelMatches("decimal", "12.3") && labelMatches("small", "0.00123")
                 && labelMatches("code", "123456") && labelMatches("note", "Plot A")
                 && labelMatches("__id__", "1")
                 && close(layer.collection().points().first().attributes.first().toDouble(), 12.3456789),
                 "Only decimal labels should be rounded, without changing the stored value");
}

bool categoricalTransparencyChecks()
{
    const float values[] = {0.0f, -0.0f, 1.0f, 2.0f, 1.0f};
    RasterData raster;
    raster.allocate(5, 1, 1, RasterData::DataType::Float32);
    std::memcpy(raster.rawData().data(), values, sizeof(values));

    RasterRenderer renderer;
    RasterRenderStyle style;
    style.colorRamp = ColorRamp::Categorical;
    const QImage categorical = renderer.render(raster, style);
    if (!check(!categorical.isNull()
               && qAlpha(categorical.pixel(0, 0)) == 0 && qAlpha(categorical.pixel(1, 0)) == 0
               && qAlpha(categorical.pixel(2, 0)) == 255 && qAlpha(categorical.pixel(3, 0)) == 255
               && categorical.pixel(2, 0) == categorical.pixel(4, 0),
               "Only zero should be transparent in the categorical palette"))
        return false;

    style.colorRamp = ColorRamp::Gray;
    const QImage gray = renderer.render(raster, style);
    return check(!gray.isNull() && qAlpha(gray.pixel(0, 0)) == 255,
                 "Zero must remain opaque in continuous palettes");
}

bool swipeChecks()
{
    ViewerSplitter split;
    auto *left = new ImageViewer;
    auto *right = new ImageViewer;
    split.addViewer(left);
    split.addViewer(right);
    split.resize(1200, 700);
    left->layerManager()->addLayer(new CanvasLayer(Qt::red));
    split.setSwipeEnabled(true);
    if (!check(!split.swipeEnabled(), "Swipe requires layers in both panels"))
        return false;

    right->layerManager()->addLayer(new CanvasLayer(Qt::blue));
    split.show();
    split.setSizes({600, 600});
    QApplication::processEvents();
    left->restoreView(QTransform::fromScale(1.2, 1.2), QPointF(1000, 750));
    right->restoreView(QTransform::fromScale(0.25, 0.25), QPointF(1000, 750));
    const auto screenPosition = [&split](ImageViewer *viewer, const QPointF &point) {
        return viewer->viewport()->mapTo(&split, viewer->mapFromScene(point));
    };
    const QPointF landmark(1000, 750);
    const QPoint leftBefore = screenPosition(left, landmark);
    const QPoint rightBefore = screenPosition(right, landmark);

    ImageViewer::setSyncEnabled(true);
    ImageViewer::setSyncZoomEnabled(true);
    split.setSwipeEnabled(true);
    QApplication::processEvents();
    const QPoint leftAtEntry = screenPosition(left, landmark);
    const QPoint rightAtEntry = screenPosition(right, landmark);
    if (!check(split.swipeEnabled()
               && (leftAtEntry - leftBefore).manhattanLength() <= 1
               && (rightAtEntry - rightBefore).manhattanLength() <= 1
               && !left->horizontalScrollBar()->isVisible()
               && !left->verticalScrollBar()->isVisible()
               && !right->horizontalScrollBar()->isVisible(),
               "Entering Swipe must preserve both positions and hide the scrollbars"))
        return false;

    const QPoint sample(720, 350);
    const auto colorAtSample = [&]() {
        const QImage image = split.grab().toImage();
        return image.pixelColor(QPointF(sample * image.devicePixelRatio()).toPoint());
    };
    if (!check(colorAtSample() == QColor(Qt::blue), "The right side must show the right viewer"))
        return false;
    auto *handle = split.handle(1);
    const QPoint handleStart = handle->rect().center();
    const QPoint handleGlobal = handle->mapToGlobal(handleStart);
    const auto moveHandle = [handle](QEvent::Type type, const QPoint &local, const QPoint &global,
                                     Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, QPointF(local), QPointF(global), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(handle, &event);
    };
    const QPoint sweep(240, 0);
    moveHandle(QEvent::MouseButtonPress, handleStart, handleGlobal, Qt::LeftButton, Qt::LeftButton);
    moveHandle(QEvent::MouseMove, handleStart + sweep, handleGlobal + sweep, Qt::NoButton, Qt::LeftButton);
    moveHandle(QEvent::MouseButtonRelease, handleStart, handleGlobal + sweep, Qt::LeftButton, Qt::NoButton);
    QApplication::processEvents();
    if (!check(colorAtSample() == QColor(Qt::red)
               && screenPosition(left, landmark) == leftAtEntry
               && screenPosition(right, landmark) == rightAtEntry
               && close(left->zoomPercent(), 120) && close(right->zoomPercent(), 25),
               "The divider must reveal the other viewer without moving or zooming either"))
        return false;

    ImageViewer::setSyncEnabled(false);
    right->setPanModeEnabled(true);
    const QPoint panStart = right->viewport()->mapFrom(&split, QPoint(1000, 350));
    mouse(*right, QEvent::MouseButtonPress, panStart, Qt::LeftButton, Qt::LeftButton);
    mouse(*right, QEvent::MouseMove, panStart + QPoint(30, 20), Qt::NoButton, Qt::LeftButton);
    mouse(*right, QEvent::MouseButtonRelease, panStart + QPoint(30, 20), Qt::LeftButton, Qt::NoButton);
    right->setPanModeEnabled(false);
    if (!check(screenPosition(right, landmark) == rightAtEntry + QPoint(30, 20)
               && screenPosition(left, landmark) == leftAtEntry,
               "A fitting image must still pan independently with Sync off"))
        return false;

    split.setSwipeEnabled(false);
    QApplication::processEvents();
    if (!check(left->width() == split.sizes().at(0) && right->width() == split.sizes().at(1)
               && left->horizontalScrollBar()->isVisible()
               && close(left->zoomPercent(), 120) && close(right->zoomPercent(), 25),
               "Exiting Swipe must restore normal split geometry without changing zoom"))
        return false;

    split.setSwipeEnabled(true);
    right->layerManager()->removeLayer(0);
    if (!check(!split.swipeEnabled() && !split.canSwipe(), "Swipe must end when a panel empties"))
        return false;
    right->layerManager()->addLayer(new CanvasLayer);
    split.setSwipeEnabled(true);
    right->setZoomPercent(1);
    const QPoint tinyBefore = screenPosition(right, landmark);
    right->horizontalScrollBar()->setValue(right->horizontalScrollBar()->value() - 20);
    if (!check(screenPosition(right, landmark) == tinyBefore + QPoint(20, 0),
               "Swipe must allow panning after zooming out to the minimum percentage"))
        return false;
    split.removeViewer(right);
    return check(!split.swipeEnabled() && split.count() == 1 && split.viewerAt(0) == left,
                 "Closing a Swipe panel must leave the other viewer in a normal split");
}

class PaintTracker : public QObject
{
public:
    QRegion painted;

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Paint)
            painted += static_cast<QPaintEvent*>(event)->region();
        return false;
    }
};

bool panRepaintChecks(ImageViewer &viewer, ImageViewer &sibling)
{
    PaintTracker activePaint, siblingPaint;
    viewer.viewport()->installEventFilter(&activePaint);
    sibling.viewport()->installEventFilter(&siblingPaint);
    const auto flushPaint = [] {
        QApplication::processEvents();
        QApplication::processEvents();
    };
    const bool syncBefore = ImageViewer::syncEnabled();
    const QPoint scrollBefore(viewer.horizontalScrollBar()->value(), viewer.verticalScrollBar()->value());
    const QPoint siblingScrollBefore(sibling.horizontalScrollBar()->value(), sibling.verticalScrollBar()->value());
    bool passed = true;
    for (bool sync : {false, true}) {
        ImageViewer::setSyncEnabled(sync);
        for (bool circle : {false, true}) {
            viewer.setMeasurementCircleVisible(circle);
            sibling.setMeasurementCircleVisible(circle);
            flushPaint();
            for (const QPoint &delta : {QPoint(23, 0), QPoint(0, 19), QPoint(-23, -19)}) {
                activePaint.painted = {};
                siblingPaint.painted = {};
                const QPoint before(viewer.horizontalScrollBar()->value(), viewer.verticalScrollBar()->value());
                viewer.horizontalScrollBar()->setValue(before.x() + delta.x());
                viewer.verticalScrollBar()->setValue(before.y() + delta.y());
                flushPaint();
                passed &= check(viewer.horizontalScrollBar()->value() != before.x()
                                || viewer.verticalScrollBar()->value() != before.y(),
                                "The pan repaint test must actually scroll the viewport");
                passed &= check(QRegion(viewer.viewport()->rect()).subtracted(activePaint.painted).isEmpty(),
                                "Panning must repaint all screen-positioned measurement labels, not leave copied trails");
                if (sync)
                    passed &= check(QRegion(sibling.viewport()->rect()).subtracted(siblingPaint.painted).isEmpty(),
                                    "Synchronized pan must also repaint the sibling's measurement overlay");
            }
        }
    }
    ImageViewer::setSyncEnabled(false);
    viewer.horizontalScrollBar()->setValue(scrollBefore.x());
    viewer.verticalScrollBar()->setValue(scrollBefore.y());
    sibling.horizontalScrollBar()->setValue(siblingScrollBefore.x());
    sibling.verticalScrollBar()->setValue(siblingScrollBefore.y());
    ImageViewer::setSyncEnabled(syncBefore);
    return passed;
}

std::array<QPointF, 3> vertices(const ImageViewer &viewer)
{
    return {viewer.measurementVertex(0), viewer.measurementVertex(1), viewer.measurementVertex(2)};
}

void doubleClick(ImageViewer &viewer, const QPoint &pos)
{
    mouse(viewer, QEvent::MouseButtonDblClick, pos, Qt::LeftButton, Qt::LeftButton);
    mouse(viewer, QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton);
}

QWidget *editor(ImageViewer &viewer)
{
    return viewer.findChild<QWidget*>(QStringLiteral("measurementEditor"));
}

void unlock(ImageViewer &viewer)
{
    for (int vertex = 0; vertex < 3; ++vertex)
        viewer.setMeasurementVertexLocked(vertex, false);
}

bool lockChecks(ImageViewer &viewer)
{
    viewer.setZoomPercent(100);
    const QPointF center = viewer.mapToScene(viewer.viewport()->rect().center());
    const std::array<QPointF, 3> points{
        center + QPointF(-90, 60), center + QPointF(90, 60), center + QPointF(-90, -120)};
    for (int mask = 0; mask < 8; ++mask) {
        unlock(viewer);
        for (int vertex = 0; vertex < 3; ++vertex) {
            viewer.setMeasurementVertex(vertex, points[vertex]);
            viewer.setMeasurementVertexLocked(vertex, mask & (1 << vertex));
        }
        if (!check(viewer.measurementTranslationAllowed() == (mask == 0),
                   "Whole-triangle translation requires all three locks to be open"))
            return false;
        for (int vertex = 0; vertex < 3; ++vertex) {
            const bool locked = mask & (1 << vertex);
            const auto before = vertices(viewer);
            viewer.setMeasurementVertex(vertex, before[vertex] + QPointF(4, 7));
            if (!check(close(viewer.measurementVertex(vertex),
                             locked ? before[vertex] : before[vertex] + QPointF(4, 7)),
                       "A lock must protect a vertex from numeric changes"))
                return false;
            viewer.setMeasurementVertex(vertex, before[vertex]);
        }
        for (int side = 0; side < 3; ++side) {
            const int next = (side + 1) % 3;
            const bool editable = bool(mask & (1 << side)) != bool(mask & (1 << next));
            const auto before = vertices(viewer);
            const double target = viewer.measurementSideLength(side) * 1.25;
            if (!check(viewer.canEditMeasurementSide(side) == editable
                       && viewer.setMeasurementSideLength(side, target) == editable,
                       "Side editing requires exactly one locked endpoint"))
                return false;
            if (editable) {
                const int fixed = mask & (1 << side) ? side : next;
                const int moving = fixed == side ? next : side;
                const QPointF expected = before[fixed] + (before[moving] - before[fixed]) * 1.25;
                if (!check(close(viewer.measurementVertex(fixed), before[fixed])
                           && close(viewer.measurementVertex(moving), expected)
                           && close(viewer.measurementSideLength(side), target)
                           && close(viewer.measurementVertex((side + 2) % 3), before[(side + 2) % 3]),
                           "Length editing must move only the free endpoint and preserve its direction"))
                    return false;
                viewer.setMeasurementVertex(moving, before[moving]);
            } else if (!check(vertices(viewer) == before, "Ineligible length edits must not change any point")) {
                return false;
            }
        }
        const auto before = vertices(viewer);
        const QPointF centroid = (points[0] + points[1] + points[2]) / 3;
        drag(viewer, centroid, centroid + QPointF(12, 8));
        if (mask != 0 && !check(vertices(viewer) == before,
                               "Dragging inside with any closed lock must leave the triangle unchanged"))
            return false;
    }
    unlock(viewer);
    for (int vertex = 0; vertex < 3; ++vertex)
        viewer.setMeasurementVertex(vertex, points[vertex]);

    QPoint padlock(-1, -1);
    for (int y = 4; y < viewer.viewport()->height() && padlock.x() < 0; y += 12) {
        for (int x = 4; x < viewer.viewport()->width(); x += 12) {
            mouse(viewer, QEvent::MouseMove, QPoint(x, y), Qt::NoButton, Qt::NoButton);
            if (viewer.viewport()->cursor().shape() == Qt::PointingHandCursor) {
                padlock = QPoint(x, y);
                break;
            }
        }
    }
    if (!check(padlock.x() >= 0, "The padlocks must expose a clickable hit area"))
        return false;
    mouse(viewer, QEvent::MouseButtonPress, padlock, Qt::LeftButton, Qt::LeftButton);
    mouse(viewer, QEvent::MouseButtonRelease, padlock, Qt::LeftButton, Qt::NoButton);
    int lockedCount = 0;
    for (int vertex = 0; vertex < 3; ++vertex)
        lockedCount += viewer.measurementVertexLocked(vertex);
    if (!check(lockedCount == 1 && vertices(viewer) == points,
               "Clicking a padlock must toggle one vertex without moving it"))
        return false;

    unlock(viewer);
    viewer.setMeasurementVertexLocked(0, true);
    const auto before = vertices(viewer);
    drag(viewer, before[0], before[0] + QPointF(20, 10));
    doubleClick(viewer, viewer.mapFromScene(before[0]));
    if (!check(vertices(viewer) == before && (!editor(viewer) || !editor(viewer)->isVisible()),
               "A locked vertex must reject dragging and the coordinate editor"))
        return false;

    bool openedLength = false;
    for (int y = 4; y < viewer.viewport()->height() && !openedLength; y += 12) {
        for (int x = 4; x < viewer.viewport()->width() && !openedLength; x += 12) {
            const QPoint point(x, y);
            mouse(viewer, QEvent::MouseMove, point, Qt::NoButton, Qt::NoButton);
            if (viewer.viewport()->cursor().shape() != Qt::IBeamCursor)
                continue;
            doubleClick(viewer, point);
            QWidget *panel = editor(viewer);
            if (!panel || !panel->isVisible())
                continue;
            auto *length = panel->findChild<QDoubleSpinBox*>("measurementSideLength");
            openedLength = length && length->isVisible() && panel->accessibleName().startsWith("AB");
            if (openedLength) {
                const double target = viewer.measurementSideLength(0) + 25;
                length->setValue(target);
                QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(length, &enter);
                if (!check(close(viewer.measurementSideLength(0), target)
                           && close(viewer.measurementVertex(0), before[0])
                           && close(viewer.measurementVertex(2), before[2]),
                           "The on-viewer length editor must honor the locks"))
                    return false;
            } else {
                QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                QApplication::sendEvent(panel, &escape);
            }
        }
    }
    if (!check(openedLength, "Eligible side labels must open their numeric length editor"))
        return false;
    unlock(viewer);
    return true;
}

bool circleChecks(ImageViewer &viewer)
{
    unlock(viewer);
    const auto saved = vertices(viewer);
    const QPointF base(1e9 + 0.125, -1e9 + 0.375);
    viewer.setMeasurementVertex(0, base);
    viewer.setMeasurementVertex(1, base + QPointF(4000, 0));
    viewer.setMeasurementVertex(2, base + QPointF(0, 3000));
    const MeasurementCircle circle = viewer.measurementCircumcircle();
    if (!check(circle.valid && !circle.unstable && close(circle.center, base + QPointF(2000, 1500))
               && close(circle.radius, 2500), "Circumcircle must remain accurate at large coordinate offsets"))
        return false;
    for (const QPointF &point : vertices(viewer)) {
        if (!check(close(QLineF(circle.center, point).length(), circle.radius),
                   "All three vertices must lie on the reported circle"))
            return false;
    }
    viewer.setMeasurementVertex(0, QPointF(0, 0));
    viewer.setMeasurementVertex(1, QPointF(1000, 0));
    viewer.setMeasurementVertex(2, QPointF(500, 1e-5));
    const MeasurementCircle flat = viewer.measurementCircumcircle();
    if (!check(flat.valid && flat.unstable, "Nearly collinear points must flag an unstable center"))
        return false;
    viewer.setMeasurementCircleVisible(true);
    if (!check(!viewer.viewport()->grab().isNull(), "Huge circumcircles must render without unbounded work"))
        return false;
    viewer.setMeasurementVertex(2, QPointF(500, 0));
    if (!check(!viewer.measurementCircumcircle().valid, "Collinear points must not report a circle"))
        return false;
    viewer.setMeasurementVertex(2, QPointF(0, 0));
    if (!check(!viewer.measurementCircumcircle().valid, "Coincident points must not report a circle"))
        return false;
    for (int vertex = 0; vertex < 3; ++vertex)
        viewer.setMeasurementVertex(vertex, saved[vertex]);
    const auto before = vertices(viewer);
    viewer.setMeasurementCircleVisible(false);
    if (!check(!viewer.measurementCircleVisible() && vertices(viewer) == before,
               "Hiding the circumcircle must preserve the triangle"))
        return false;
    viewer.setMeasurementCircleVisible(true);
    return true;
}

bool scaleChecks(ImageViewer &viewer)
{
    unlock(viewer);
    const auto saved = vertices(viewer);
    const std::array<QPointF, 3> original{QPointF(0, 0), QPointF(400, 0), QPointF(0, 300)};
    for (int i = 0; i < 3; ++i)
        viewer.setMeasurementVertex(i, original[i]);
    const MeasurementCircle initial = viewer.measurementCircumcircle();
    const std::array<double, 3> angles{viewer.measurementAngleDegrees(0),
        viewer.measurementAngleDegrees(1), viewer.measurementAngleDegrees(2)};
    const double zoom = viewer.zoomPercent();
    viewer.setMeasurementCircleVisible(false);
    for (double radius : {500.0, 62.5, 2500.0, 0.01, 250.0}) {
        if (!check(viewer.canScaleMeasurement() && viewer.setMeasurementRadius(radius),
                   "A valid unlocked triangle must scale even with the circle hidden"))
            return false;
        const MeasurementCircle circle = viewer.measurementCircumcircle();
        if (!check(circle.valid && close(circle.center, initial.center) && close(circle.radius, radius)
                   && close(viewer.zoomPercent(), zoom), "Scaling must preserve O and viewer zoom"))
            return false;
        for (int vertex = 0; vertex < 3; ++vertex) {
            const QPointF expected = initial.center + (original[vertex] - initial.center) * (radius / initial.radius);
            if (!check(close(viewer.measurementVertex(vertex), expected)
                       && close(viewer.measurementAngleDegrees(vertex), angles[vertex]),
                       "Uniform scaling must preserve all vertex directions and angles"))
                return false;
        }
    }
    for (int mask = 0; mask < 8; ++mask) {
        for (int i = 0; i < 3; ++i)
            viewer.setMeasurementVertexLocked(i, mask & (1 << i));
        const auto before = vertices(viewer);
        if (!check(viewer.canScaleMeasurement() == (mask == 0)
                   && viewer.setMeasurementRadius(500) == (mask == 0),
                   "Any closed lock must disable whole-triangle scaling"))
            return false;
        if (mask && !check(vertices(viewer) == before, "Rejected scaling must not change locked geometry"))
            return false;
        unlock(viewer);
    }
    for (double invalid : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
        const auto before = vertices(viewer);
        if (!check(!viewer.setMeasurementRadius(invalid) && vertices(viewer) == before,
                   "Zero, negative and non-finite radii must leave all vertices unchanged"))
            return false;
    }
    viewer.setMeasurementVertex(0, QPointF(1e9, 1e9));
    viewer.setMeasurementVertex(1, QPointF(1e9 + 400, 1e9));
    viewer.setMeasurementVertex(2, QPointF(1e9, 1e9 + 300));
    const auto large = vertices(viewer);
    if (!check(!viewer.setMeasurementRadius(1e-100) && vertices(viewer) == large,
               "Floating-point collapse must be rejected atomically"))
        return false;
    viewer.setMeasurementVertex(0, QPointF(0, 0));
    viewer.setMeasurementVertex(1, QPointF(100, 0));
    viewer.setMeasurementVertex(2, QPointF(200, 0));
    const auto aligned = vertices(viewer);
    if (!check(!viewer.canScaleMeasurement() && !viewer.setMeasurementRadius(100)
               && vertices(viewer) == aligned, "An undefined circumcenter cannot be used to scale"))
        return false;
    for (int i = 0; i < 3; ++i)
        viewer.setMeasurementVertex(i, saved[i]);
    viewer.setMeasurementCircleVisible(true);
    return true;
}

bool radiusToolbarLayoutChecks(const QString &screenshotPath)
{
    ImageViewer viewer;
    viewer.layerManager()->addLayer(new CanvasLayer);
    viewer.setMeasureDistanceEnabled(true);
    QMainWindow window;
    window.setCentralWidget(new QWidget);
    auto *interaction = window.addToolBar("Interaction");
    interaction->addAction("Pan");
    interaction->addAction("Zoom");
    auto *toolbar = window.addToolBar("Measurement");
    toolbar->addAction("Triangle");
    toolbar->addAction("Circle");
    auto *control = new MeasurementRadiusControl;
    control->setViewer(&viewer);
    toolbar->addWidget(control);
    window.resize(1366, 300);
    window.show();
    const auto compact = [](MeasurementRadiusControl *widget) {
        const auto *slider = widget->findChild<QSlider*>("measurementRadiusSlider");
        const auto *spin = widget->findChild<QDoubleSpinBox*>("measurementRadiusSpin");
        return widget->width() <= widget->sizeHint().width() + 1
            && spin->x() - slider->geometry().right() - 1 <= 4;
    };
    for (int width : {1366, 1920, 900}) {
        window.resize(width, 300);
        QApplication::processEvents();
        if (!check(compact(control),
                   "A docked measurement control must not stretch or distribute surplus toolbar space"))
            return false;
    }
    if (!screenshotPath.isEmpty() && !toolbar->grab().save(screenshotPath + ".docked.png"))
        return false;
    QToolBar floating;
    floating.addAction("Triangle");
    floating.addAction("Circle");
    auto *floatingControl = new MeasurementRadiusControl;
    floatingControl->setViewer(&viewer);
    floating.addWidget(floatingControl);
    floating.show();
    QApplication::processEvents();
    if (!check(compact(floatingControl)
               && control->width() == floatingControl->width(),
               "Docked and floating radius controls must retain the same compact width"))
        return false;
    if (!screenshotPath.isEmpty() && !floating.grab().save(screenshotPath + ".floating.png"))
        return false;
    return true;
}

bool radiusControlChecks(const QString &screenshotPath)
{
    QTemporaryDir directory;
    QString error;
    auto writeImage = [&](const QString &name, int width, int height) {
        RasterData raster;
        raster.allocate(width, height, 1, RasterData::DataType::UInt8);
        raster.rawData().fill(0);
        const QString path = directory.filePath(name);
        return TiffWriter::write(path, raster, &error) ? path : QString();
    };
    const QString smallPath = writeImage("small.tif", 120, 160);
    const QString largePath = writeImage("large.tif", 300, 400);
    if (!check(directory.isValid() && !smallPath.isEmpty() && !largePath.isEmpty(),
               "Radius controls need two real reference images"))
        return false;
    ImageViewer viewer, sibling;
    auto *small = new ImageLayer(smallPath);
    auto *large = new ImageLayer(largePath);
    viewer.layerManager()->addLayer(small);
    viewer.layerManager()->addLayer(large);
    viewer.setCoordinateReferenceImage(small);
    viewer.setMeasureDistanceEnabled(true);
    for (int i = 0; i < 3; ++i)
        viewer.setMeasurementVertex(i, std::array<QPointF, 3>{QPointF(0, 0), QPointF(60, 0), QPointF(0, 80)}[i]);
    MeasurementRadiusControl control;
    control.setViewer(&viewer);
    auto *slider = control.findChild<QSlider*>("measurementRadiusSlider");
    auto *spin = control.findChild<QDoubleSpinBox*>("measurementRadiusSpin");
    if (!check(slider && spin && slider->isEnabled() && spin->isEnabled() && close(spin->value(), 50),
               "Radius controls must reflect an existing measurement without rounding its geometry"))
        return false;
    const auto original = vertices(viewer);
    const QPointF precise = original[1] + QPointF(0.12345, 0.54321);
    viewer.setMeasurementVertex(1, precise);
    if (!check(viewer.measurementVertex(1) == precise,
               "Refreshing a rounded radius display must not round the actual vertices"))
        return false;
    viewer.setMeasurementVertex(1, original[1]);
    if (!screenshotPath.isEmpty()) {
        control.resize(control.sizeHint());
        if (!check(control.grab().save(screenshotPath), "The radius toolbar control must render"))
            return false;
    }
    const QPointF center = viewer.measurementCircumcircle().center;
    slider->setValue(slider->maximum());
    if (!check(close(spin->value(), 200) && close(viewer.measurementCircumcircle().radius, 200)
               && close(viewer.measurementCircumcircle().center, center),
               "The initial slider maximum must equal the reference image diagonal"))
        return false;
    spin->setValue(400);
    if (!check(close(viewer.measurementCircumcircle().radius, 400)
               && slider->value() == slider->maximum(), "Numeric entry must expand the slider past the diagonal"))
        return false;
    slider->setValue(slider->maximum() / 2);
    const double halfRadius = viewer.measurementCircumcircle().radius;
    if (!check(halfRadius > 0 && halfRadius < 100, "The radius slider must offer nonlinear fine control"))
        return false;
    slider->setValue(slider->maximum());
    if (!check(close(viewer.measurementCircumcircle().radius, 400),
               "Shrinking must not change an expanded slider range or cause a release jump"))
        return false;
    viewer.setCoordinateReferenceImage(large);
    slider->setValue(slider->maximum());
    if (!check(close(viewer.measurementCircumcircle().radius, 500),
               "Changing the reference image must update the slider's diagonal"))
        return false;
    viewer.setZoomPercent(200);
    viewer.setMeasurementCircleVisible(false);
    if (!check(spin->isEnabled() && close(spin->value(), 500),
               "Hiding the circle or zooming must not alter pixel radius or disable scaling"))
        return false;
    const auto beforeLock = vertices(viewer);
    viewer.setMeasurementVertexLocked(1, true);
    if (!check(!spin->isEnabled() && !slider->isEnabled() && spin->toolTip().contains("Unlock")
               && vertices(viewer) == beforeLock, "Locks must disable both controls with an explanation"))
        return false;
    viewer.setMeasurementVertexLocked(1, false);
    if (!check(spin->isEnabled() && slider->isEnabled(), "Unlocking must restore the controls"))
        return false;
    slider->setValue(slider->minimum());
    if (!check(close(viewer.measurementCircumcircle().radius, 0.01)
               && close(viewer.measurementCircumcircle().center, center),
               "The slider minimum must remain positive, preserving the figure and O"))
        return false;
    sibling.layerManager()->addLayer(new CanvasLayer);
    sibling.setMeasureDistanceEnabled(true);
    const auto inactive = vertices(viewer);
    control.setViewer(&sibling);
    spin->setValue(123.45);
    if (!check(close(sibling.measurementCircumcircle().radius, 123.45)
               && vertices(viewer) == inactive, "Toolbar scaling must affect only the selected viewer"))
        return false;
    sibling.setMeasurementVertex(0, QPointF(0, 0));
    sibling.setMeasurementVertex(1, QPointF(100, 0));
    sibling.setMeasurementVertex(2, QPointF(200, 0));
    if (!check(!spin->isEnabled() && !slider->isEnabled() && spin->toolTip().contains("aligned"),
               "Degenerate geometry must disable the radius controls with an explanation"))
        return false;
    sibling.setMeasureDistanceEnabled(false);
    if (!check(!spin->isEnabled() && spin->text().contains("-"), "Clearing a measurement must clear its radius"))
        return false;
    control.setViewer(nullptr);
    if (!check(!spin->isEnabled() && !slider->isEnabled(), "No active viewer must disable radius controls"))
        return false;
    auto *temporaryViewer = new ImageViewer;
    temporaryViewer->layerManager()->addLayer(new CanvasLayer);
    temporaryViewer->setMeasureDistanceEnabled(true);
    control.setViewer(temporaryViewer);
    delete temporaryViewer;
    if (!check(!spin->isEnabled() && !slider->isEnabled(), "Closing a viewer must safely detach its radius control"))
        return false;
    return true;
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setFont(QFont(QStringLiteral("Segoe UI"), 9));
    if (!attributeTableZoomChecks())
        return 38;
    if (!pointLabelPrecisionChecks())
        return 37;
    if (!categoricalTransparencyChecks())
        return 36;
    if (!swipeChecks())
        return 35;
    ViewerSplitter split;
    auto *left = new ImageViewer;
    auto *right = new ImageViewer;
    split.addViewer(left);
    split.addViewer(right);
    split.resize(1200, 700);
    left->layerManager()->addLayer(new CanvasLayer);
    right->layerManager()->addLayer(new CanvasLayer);
    split.show();
    app.processEvents();
    left->setMeasureDistanceEnabled(true);
    right->setMeasureDistanceEnabled(true);

    if (!panRepaintChecks(*left, *right))
        return 28;

    if (!check(left->measurementVisible()
               && close(left->measurementAngleDegrees(0), 90)
               && close(left->measurementAngleDegrees(1), 45)
               && close(left->measurementAngleDegrees(2), 45)
               && close(left->measurementSideLength(1),
                        std::hypot(left->measurementSideLength(0), left->measurementSideLength(2))),
               "Activation must show a closed right triangle with three lengths and angles"))
        return 1;
    for (const QPointF &point : vertices(*left)) {
        if (!check(left->viewport()->rect().contains(left->mapFromScene(point)),
                   "Initial vertices must be inside the viewport"))
            return 2;
    }

    const auto rightBefore = vertices(*right);
    for (int vertex = 0; vertex < 3; ++vertex) {
        const auto before = vertices(*left);
        const QPointF target = before[vertex] + QPointF(20.125, -10.375);
        left->setMeasurementVertex(vertex, target);
        for (int other = 0; other < 3; ++other) {
            if (!check(close(left->measurementVertex(other), other == vertex ? target : before[other]),
                       "Numeric editing must move only the chosen vertex"))
                return 3;
        }
    }
    if (!check(vertices(*right) == rightBefore, "Measurement edits must remain local to the viewer"))
        return 4;

    // Put all handles at integer scene positions for exact drag comparisons.
    const QPointF center = left->mapToScene(left->viewport()->rect().center());
    left->setMeasurementVertex(0, center + QPointF(-100, 80));
    left->setMeasurementVertex(1, center + QPointF(100, 80));
    left->setMeasurementVertex(2, center + QPointF(-100, -100));
    for (int vertex = 0; vertex < 3; ++vertex) {
        const auto before = vertices(*left);
        const QPointF target = before[vertex] + QPointF(20, 10);
        drag(*left, before[vertex], target);
        for (int other = 0; other < 3; ++other) {
            if (!check(close(left->measurementVertex(other), other == vertex ? target : before[other]),
                       "Every handle must move independently"))
                return 5;
        }
    }

    const auto beforeTranslation = vertices(*left);
    const QPointF centroid = (beforeTranslation[0] + beforeTranslation[1] + beforeTranslation[2]) / 3;
    const double angleBefore = left->measurementAngleDegrees(0);
    drag(*left, centroid, centroid + QPointF(30, -20));
    for (int vertex = 0; vertex < 3; ++vertex) {
        if (!check(close(left->measurementVertex(vertex), beforeTranslation[vertex] + QPointF(30, -20)),
                   "Dragging inside must translate the whole triangle"))
            return 6;
    }
    if (!check(close(left->measurementAngleDegrees(0), angleBefore),
               "Whole-triangle translation must preserve the angles"))
        return 7;

    for (int vertex = 0; vertex < 3; ++vertex) {
        const auto before = vertices(*left);
        doubleClick(*left, left->mapFromScene(before[vertex]));
        if (!check(editor(*left) && editor(*left)->isVisible(),
                   "Double-clicking a vertex must open its on-viewer coordinate editor"))
            return 8;
        auto *x = editor(*left)->findChild<QDoubleSpinBox*>("measurementVertexX");
        auto *y = editor(*left)->findChild<QDoubleSpinBox*>("measurementVertexYDown");
        if (!check(x && y && close(x->value(), before[vertex].x())
                   && close(y->value(), before[vertex].y()), "The editor must show that vertex's coordinates"))
            return 9;
        const QPointF target = before[vertex] + QPointF(0.5, -0.25);
        x->setValue(target.x());
        y->setValue(target.y());
        if (!check(vertices(*left) == before, "Draft coordinates must not apply before confirmation"))
            return 10;
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(x, &enter);
        for (int other = 0; other < 3; ++other) {
            if (!check(close(left->measurementVertex(other), other == vertex ? target : before[other]),
                       "Enter must apply only the edited vertex"))
                return 11;
        }
        if (!check(!editor(*left)->isVisible(), "Confirmation must close the editor"))
            return 12;
    }

    const auto beforeCancel = vertices(*left);
    doubleClick(*left, left->mapFromScene(beforeCancel[1]));
    auto *x = editor(*left)->findChild<QDoubleSpinBox*>("measurementVertexX");
    x->setValue(x->value() + 40);
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(x, &escape);
    if (!check(vertices(*left) == beforeCancel && left->measurementVisible()
               && !editor(*left)->isVisible(), "Escape in the editor must cancel without clearing the triangle"))
        return 13;

    QPoint coordinateLabel(-1, -1);
    const QPoint aScreen = left->mapFromScene(left->measurementVertex(0));
    for (int y = qMax(4, aScreen.y() - 80);
         y < qMin(left->viewport()->height(), aScreen.y() + 100) && coordinateLabel.x() < 0; y += 12) {
        for (int xPos = qMax(4, aScreen.x() - 260);
             xPos < qMin(left->viewport()->width(), aScreen.x() + 200); xPos += 12) {
            mouse(*left, QEvent::MouseMove, QPoint(xPos, y), Qt::NoButton, Qt::NoButton);
            if (left->viewport()->cursor().shape() == Qt::IBeamCursor) {
                coordinateLabel = QPoint(xPos, y);
                break;
            }
        }
    }
    if (!check(coordinateLabel.x() >= 0, "Coordinate labels must advertise editing with the cursor"))
        return 14;
    doubleClick(*left, coordinateLabel);
    if (!check(editor(*left)->isVisible(), "Double-clicking the coordinate text must open its editor"))
        return 15;
    left->setZoomPercent(200);
    if (!check(!editor(*left)->isVisible(), "Zoom must dismiss an editor tied to an old screen position"))
        return 16;

    const QPointF beforeZoomDrag = left->measurementVertex(1);
    const QPoint screen = left->mapFromScene(beforeZoomDrag);
    mouse(*left, QEvent::MouseButtonPress, screen + QPoint(6, 0), Qt::LeftButton, Qt::LeftButton);
    mouse(*left, QEvent::MouseMove, screen + QPoint(26, 0), Qt::NoButton, Qt::LeftButton);
    mouse(*left, QEvent::MouseButtonRelease, screen + QPoint(26, 0), Qt::LeftButton, Qt::NoButton);
    if (!check(close(left->measurementVertex(1), beforeZoomDrag + QPointF(10, 0)),
               "Handle capture must remain screen-sized and must not jump on press"))
        return 17;

    const QPoint panHandle = left->mapFromScene(left->measurementVertex(1));
    mouse(*left, QEvent::MouseButtonPress, panHandle, Qt::LeftButton, Qt::LeftButton);
    const auto beforePan = vertices(*left);
    key(*left, QEvent::KeyPress, Qt::Key_Space);
    mouse(*left, QEvent::MouseButtonRelease, panHandle + QPoint(30, 30), Qt::LeftButton, Qt::NoButton);
    key(*right, QEvent::KeyRelease, Qt::Key_Space);
    if (!check(vertices(*left) == beforePan, "Temporary pan across split panels must cancel vertex dragging"))
        return 18;

    const QPointF origin = left->measurementVertex(0);
    left->setMeasurementVertex(1, origin + QPointF(80, 0));
    left->setMeasurementVertex(2, origin + QPointF(-80, 0));
    if (!check(close(left->measurementAngleDegrees(0), 180)
               && close(left->measurementAngleDegrees(1), 0),
               "A collinear triangle must still report its defined angles"))
        return 19;
    left->setMeasurementVertex(1, origin);
    if (!check(!std::isfinite(left->measurementAngleDegrees(0)), "Coincident vertices have undefined angles"))
        return 20;
    drag(*left, origin, origin + QPointF(50, 0));
    if (!check(close(left->measurementVertex(1), origin + QPointF(50, 0))
               && close(left->measurementVertex(0), origin),
               "Coincident vertices must remain separable by dragging"))
        return 21;

    if (!lockChecks(*left) || !circleChecks(*left) || !scaleChecks(*left)
        || !radiusToolbarLayoutChecks(argc > 1 ? QString::fromLocal8Bit(argv[1]) + ".toolbar" : QString())
        || !radiusControlChecks(argc > 1 ? QString::fromLocal8Bit(argv[1]) + ".radius.png" : QString()))
        return 27;

    const QImage rendered = right->viewport()->grab().toImage();
    if (!check(!rendered.isNull(), "Triangle annotations must render"))
        return 22;
    if (argc > 1) {
        const QString path = QString::fromLocal8Bit(argv[1]);
        rendered.save(path);
        split.resize(1800, 950);
        app.processEvents();
        right->viewport()->grab().save(path + ".wide.png");
        doubleClick(*right, right->mapFromScene(right->measurementVertex(2)));
        right->viewport()->grab().save(path + ".editor.png");
        QKeyEvent cancelEditor(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(editor(*right)->findChild<QDoubleSpinBox*>("measurementVertexX"),
                                &cancelEditor);
        split.resize(700, 600);
        app.processEvents();
        right->setMeasureDistanceEnabled(false);
        right->setMeasureDistanceEnabled(true);
        right->viewport()->grab().save(path + ".narrow.png");
    }

    doubleClick(*left, left->mapFromScene(left->measurementVertex(2)));
    left->hide();
    if (!check(!editor(*left)->isVisible(), "Hiding a viewer must dismiss its coordinate editor"))
        return 23;
    left->show();
    app.processEvents();
    key(*left, QEvent::KeyPress, Qt::Key_Escape);
    if (!check(!left->measurementVisible() && right->measurementVisible(), "Escape must clear only this viewer"))
        return 24;
    mouse(*left, QEvent::MouseButtonPress, left->viewport()->rect().center(), Qt::LeftButton, Qt::LeftButton);
    mouse(*left, QEvent::MouseButtonRelease, left->viewport()->rect().center(), Qt::LeftButton, Qt::NoButton);
    if (!check(left->measurementVisible() && close(left->measurementAngleDegrees(0), 90),
               "A click after clearing must restore the triangle"))
        return 25;
    left->layerManager()->clearAll();
    if (!check(!left->measureDistanceEnabled() && !left->measurementVisible(),
               "Removing the last layer must disable measurement"))
        return 26;
    qInfo() << "Triangle measurement checks passed";
    return 0;
}
