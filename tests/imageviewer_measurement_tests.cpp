// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointlayer.h"
#include "pointitem.h"
#include "pointattributetablewindow.h"
#include "imageviewer.h"
#include "imagelayer.h"
#include "measurementradiuscontrol.h"
#include "navigatorwindow.h"
#include "comparisonwindow.h"
#include "tiffwriter.h"
#include "tiffreader.h"
#include "layer.h"
#include "layermanager.h"
#include "rasterrenderer.h"
#include "viewersplitter.h"

#include <QApplication>
#include <QDebug>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDoubleSpinBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QGraphicsScene>
#include <QGraphicsPixmapItem>
#include <QImage>
#include <QMainWindow>
#include <QMenu>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QTemporaryDir>
#include <QTableView>
#include <QToolBar>
#include <QTimer>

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

bool autoloadContextMenuChecks()
{
    ImageViewer viewer;
    viewer.resize(400, 300);
    viewer.show();
    QApplication::processEvents();
    int requests = 0;
    int otherRequests = 0;
    QObject::connect(&viewer, &ImageViewer::autoloadRequested, [&]() { ++requests; });
    QObject::connect(&viewer, &ImageViewer::reloadRequested, [&]() { ++otherRequests; });
    QObject::connect(&viewer, &ImageViewer::closeRequested, [&]() { ++otherRequests; });
    bool menuValid = false;
    const auto openMenu = [&](bool available) {
        viewer.setAutoloadAvailable(available);
        menuValid = false;
        QTimer::singleShot(0, [&]() {
            auto *menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!menu)
                return;
            const auto actions = menu->actions();
            menuValid = actions.size() == 3 && actions[0]->text() == "Close panel"
                && actions[1]->text() == "Reload" && actions[2]->text() == "Autoload"
                && actions[2]->isEnabled() == available;
            if (menuValid && available) {
                menu->setActiveAction(actions[2]);
                QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(menu, &enter);
            } else {
                menu->close();
            }
        });
        QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(40, 40),
                               viewer.viewport()->mapToGlobal(QPoint(40, 40)));
        QApplication::sendEvent(viewer.viewport(), &event);
        return menuValid;
    };
    return check(openMenu(false) && requests == 0 && openMenu(true)
                 && requests == 1 && otherRequests == 0,
                 "Context-menu Autoload must reflect availability and request only Autoload");
}

bool layerInsertionChecks()
{
    QTemporaryDir directory;
    QFile csv(directory.filePath("points.csv"));
    if (!csv.open(QIODevice::WriteOnly) || csv.write("x,y_down\n10.5,12.5\n") < 0)
        return false;
    csv.close();
    RasterData raster;
    raster.allocate(50, 40, 1, RasterData::DataType::UInt8);
    std::memset(raster.rawData().data(), 1, raster.rawData().size());
    const QString maskPath = directory.filePath("mask.tif");
    QString error;
    if (!TiffWriter::write(maskPath, raster, &error))
        return false;
    ImageViewer viewer;
    auto *manager = viewer.layerManager();
    auto *mask = new ImageLayer(maskPath);
    manager->addLayer(mask);
    viewer.setCoordinateReferenceImage(mask);
    viewer.setMaskEditEnabled(true);
    auto *points = new PointLayer(csv.fileName(), viewer.scene());
    manager->addLayer(points);
    viewer.setPointEditEnabled(true);
    points->setSelectedPointIndices({0}, 0);
    int activeChanges = 0;
    QObject::connect(manager, &LayerManager::activeLayerChanged,
                     [&](Layer *) { ++activeChanges; });
    auto *inserted = new CanvasLayer;
    if (!check(manager->insertLayer(1, inserted, false)
               && manager->layerAt(0) == points && manager->layerAt(1) == inserted
               && manager->layerAt(2) == mask && manager->activeLayer() == points
               && activeChanges == 0 && points->editMode() && points->canEdit()
               && points->selectedPointIndices() == QSet<int>{0}
               && mask->binaryMaskEditMode() && viewer.coordinateReferenceImage() == mask
               && QFile::exists(csv.fileName() + ".bak") && QFile::exists(maskPath + ".bak"),
               "Non-activating insertion must preserve order, reference, point selection and both edit backups"))
        return false;
    class CancelledLayer : public CanvasLayer {
    public:
        bool lastBuildCanceled() const override { return true; }
    };
    if (!check(!manager->insertLayer(0, new CancelledLayer, false)
               && manager->layerCount() == 3 && manager->activeLayer() == points
               && activeChanges == 0, "Cancelled insertion must leave existing layers untouched"))
        return false;
    auto *normal = new CanvasLayer;
    manager->addLayer(normal);
    return check(manager->activeLayer() == normal && manager->layerAt(0) == normal
                 && activeChanges == 1, "Normal Add layer must retain its existing activation behavior");
}

bool comparisonLayerNameChecks()
{
    QTemporaryDir directory;
    const QString firstDirectory = directory.filePath("img_l0");
    const QString secondDirectory = directory.filePath("mask_l0");
    const QString thirdDirectory = directory.filePath("other");
    if (!directory.isValid() || !QDir().mkpath(firstDirectory)
        || !QDir().mkpath(secondDirectory) || !QDir().mkpath(thirdDirectory))
        return false;
    RasterData raster;
    raster.allocate(8, 8, 1, RasterData::DataType::UInt8);
    raster.rawData().fill(0);
    QString error;
    const QString firstPath = QDir(firstDirectory).filePath("same.tif");
    const QString secondPath = QDir(secondDirectory).filePath("same.tif");
    const QString thirdPath = QDir(thirdDirectory).filePath("unique.tif");
    for (const auto &path : {firstPath, secondPath, thirdPath}) {
        if (!TiffWriter::write(path, raster, &error))
            return false;
    }
    ImageViewer viewer;
    auto *manager = viewer.layerManager();
    auto *first = new ImageLayer(firstPath);
    manager->addLayer(first);
    ComparisonWindow comparison;
    comparison.setViewer(&viewer);
    auto *combo = comparison.findChild<QComboBox*>("ComparisonImage");
    if (!check(combo && combo->count() == 1 && combo->currentText() == "same.tif",
               "Unique filenames must retain the layer name used by Layers"))
        return false;
    auto *second = new ImageLayer(secondPath);
    manager->addLayer(second);
    if (!check(combo->count() == 2 && combo->findText("img_l0/same.tif") >= 0
               && combo->findText("mask_l0/same.tif") >= 0
               && combo->currentText() == "img_l0/same.tif"
               && manager->displayName(first) == "img_l0/same.tif"
               && manager->displayName(second) == "mask_l0/same.tif",
               "Repeated TIFF basenames must include their collection folder, without changing the chosen image"))
        return false;
    combo->setCurrentIndex(combo->findText("mask_l0/same.tif"));
    auto *third = new ImageLayer(thirdPath);
    manager->addLayer(third);
    third->rename("Renamed unique layer");
    if (!check(combo->findText("Renamed unique layer") >= 0
               && combo->currentText() == "mask_l0/same.tif"
               && combo->currentData(Qt::ToolTipRole).toString() == secondPath,
               "Names of unselected layers must refresh while selection and full-path tooltips remain intact"))
        return false;
    manager->moveLayer(manager->indexOf(second), 0);
    if (!check(combo->currentIndex() == 0 && combo->currentText() == "mask_l0/same.tif",
               "Reordering layers must preserve the selected comparison image by identity"))
        return false;
    manager->removeLayer(manager->indexOf(first));
    if (!check(combo->currentText() == "same.tif",
               "A surviving filename must return to the normal label when it is no longer ambiguous"))
        return false;
    second->rename("Renamed selected layer");
    return check(combo->currentText() == "Renamed selected layer"
                 && manager->displayName(second) == combo->currentText()
                 && manager->displayName(nullptr).isEmpty(),
                 "The selected comparison label must follow the same naming rule as Layers");
}

bool comparisonWindowChecks(const QString &screenshotPath)
{
    QTemporaryDir directory;
    RasterData raster;
    raster.allocate(1024, 768, 3, RasterData::DataType::UInt8);
    auto *bytes = reinterpret_cast<quint8*>(raster.rawData().data());
    for (int y = 0; y < 768; ++y) {
        for (int x = 0; x < 1024; ++x) {
            const int offset = y * 1024 + x;
            bytes[offset] = static_cast<quint8>((x / 16 * 31) % 251);
            bytes[1024 * 768 + offset] = static_cast<quint8>((y / 16 * 47) % 251);
            bytes[2 * 1024 * 768 + offset] = static_cast<quint8>(((x / 16 + y / 16) * 59) % 251);
        }
    }
    QString error;
    const QString firstPath = directory.filePath("first.tif");
    const QString secondPath = directory.filePath("second.tif");
    if (!directory.isValid() || !TiffWriter::write(firstPath, raster, &error)
        || !TiffWriter::write(secondPath, raster, &error))
        return false;
    QMainWindow host;
    auto *viewer = new ImageViewer;
    host.setCentralWidget(viewer);
    host.resize(820, 650);
    host.move(80, 60);
    auto *first = new ImageLayer(firstPath);
    auto *second = new ImageLayer(secondPath);
    auto configure = [](ImageLayer *layer) {
        auto style = layer->style().render;
        style.mode = RasterRenderMode::Rgb;
        style.redBand = 0;
        style.greenBand = 1;
        style.blueBand = 2;
        style.tailTrim = false;
        style.manualRangeEnabled = true;
        style.manualMin = 0;
        style.manualMax = 255;
        layer->setRenderStyle(style);
    };
    auto *manager = viewer->layerManager();
    manager->addLayer(first);
    manager->addLayer(second);
    configure(first);
    configure(second);
    second->pixmapItem()->setPos(37, 21);
    second->pixmapItem()->setScale(0.9);
    second->pixmapItem()->setOffset(7, 9);
    manager->setVisibility(manager->indexOf(second), false);
    viewer->setCoordinateReferenceImage(first);
    QFile csv(directory.filePath("points.csv"));
    if (!csv.open(QIODevice::WriteOnly))
        return false;
    const QByteArray originalCsv = "x,y_down\n200.5,200.5\n";
    csv.write(originalCsv);
    csv.close();
    auto *points = new PointLayer(csv.fileName(), viewer->scene());
    manager->addLayer(points);
    viewer->setPointEditEnabled(true);
    host.show();
    viewer->setZoomPercent(200);
    viewer->centerOn(450, 350);
    ComparisonWindow comparison(&host);
    comparison.setViewer(viewer);
    comparison.resize(360, 300);
    comparison.show();
    QApplication::processEvents();
    auto *combo = comparison.findChild<QComboBox*>("ComparisonImage");
    auto *canvas = comparison.findChild<QWidget*>("ComparisonCanvas");
    const auto placeCanvas = [&](const QPoint &global) {
        comparison.move(comparison.pos() + global - canvas->mapToGlobal(QPoint()));
        QApplication::processEvents();
    };
    const auto verify = [&](ImageViewer *sourceViewer, ImageLayer *sourceLayer) {
        QApplication::processEvents();
        const QImage actual = canvas->grab().toImage();
        const qreal dpr = canvas->devicePixelRatioF();
        const QPointF origin = canvas->mapToGlobal(QPoint());
        const QPointF viewportOrigin = sourceViewer->viewport()->mapToGlobal(QPoint());
        const QRectF exposed = sourceViewer->exposedViewportRect();
        const auto *item = sourceLayer ? sourceLayer->pixmapItem() : nullptr;
        const QPixmap pixmap = item ? item->pixmap() : QPixmap();
        const QImage pixels = pixmap.toImage();
        int checked = 0;
        int white = 0;
        for (int y = 9; y < actual.height(); y += 23) {
            for (int x = 9; x < actual.width(); x += 29) {
                QColor expected(Qt::white);
                const QPointF viewportPoint = origin + QPointF((x + 0.5) / dpr, (y + 0.5) / dpr)
                    - viewportOrigin;
                if (item && exposed.contains(viewportPoint)) {
                    const QPointF scene = sourceViewer->viewportTransform().inverted().map(viewportPoint);
                    const QPointF pixel = (item->mapFromScene(scene) - item->offset()) * pixmap.devicePixelRatioF();
                    const int col = static_cast<int>(std::floor(pixel.x()));
                    const int row = static_cast<int>(std::floor(pixel.y()));
                    if (col >= 0 && row >= 0 && col < pixels.width() && row < pixels.height()) {
                        // Avoid nearest-neighbor boundaries while testing fractional transforms.
                        if (col % 16 < 2 || col % 16 > 13 || row % 16 < 2 || row % 16 > 13)
                            continue;
                        expected = pixels.pixelColor(col, row);
                    }
                }
                if (actual.pixelColor(x, y) != expected) {
                    qCritical() << "Comparison pixel mismatch" << x << y
                                << actual.pixelColor(x, y) << expected;
                    return false;
                }
                ++checked;
                white += expected == QColor(Qt::white);
            }
        }
        return checked > 20 && (sourceLayer || white == checked);
    };
    const QTransform originalTransform = viewer->viewTransform();
    const QPointF originalCenter = viewer->viewCenter();
    if (!check(combo && canvas && combo->count() == 2 && comparison.parentWidget() == &host
               && comparison.windowType() == Qt::Tool
               && !comparison.windowFlags().testFlag(Qt::FramelessWindowHint)
               && !comparison.windowFlags().testFlag(Qt::WindowStaysOnTopHint),
               "Comparison must use an owned native window with all loaded images in its selector"))
        return false;
    placeCanvas(viewer->viewport()->mapToGlobal(QPoint(150, 120)));
    combo->setCurrentIndex(combo->findText(second->name()));
    if (!check(verify(viewer, second) && !second->isVisible() && points->canEdit()
               && manager->activeLayer() == points && viewer->coordinateReferenceImage() == first,
               "A hidden comparison image must align in screen coordinates without changing Layers or reference"))
        return false;
    comparison.move(comparison.pos() + QPoint(37, -19));
    comparison.resize(410, 330);
    if (!check(verify(viewer, second) && viewer->viewTransform() == originalTransform
               && viewer->viewCenter() == originalCenter,
               "Moving or resizing Comparison must reveal a new crop, never recenter or navigate the viewer"))
        return false;
    viewer->centerOn(500, 400);
    viewer->setZoomPercent(150);
    if (!check(verify(viewer, second), "Comparison must follow viewer pan and zoom"))
        return false;
    class PaintCounter : public QObject {
    public:
        int paints = 0;
        bool eventFilter(QObject *, QEvent *event) override {
            if (event->type() == QEvent::Paint)
                ++paints;
            return false;
        }
    } counter;
    canvas->installEventFilter(&counter);
    for (const QPoint &step : {QPoint(3, 0), QPoint(-2, 4), QPoint(0, -3)}) {
        const int before = counter.paints;
        comparison.move(comparison.pos() + step);
        if (!check(counter.paints > before,
                   "Moving Comparison must repaint its canvas before returning to the event loop"))
            return false;
    }
    if (!check(verify(viewer, second),
               "Immediate Comparison repaints must preserve alignment after direction changes"))
        return false;
    comparison.hide();
    const int hiddenPaints = counter.paints;
    comparison.move(comparison.pos() + QPoint(5, 3));
    if (!check(counter.paints == hiddenPaints,
               "Moving a hidden Comparison must not paint its canvas"))
        return false;
    comparison.show();
    QApplication::processEvents();
    counter.paints = 0;
    host.move(host.pos() + QPoint(40, 25));
    QApplication::processEvents();
    if (!check(counter.paints > 0 && verify(viewer, second),
               "Moving the main window must invalidate the globally anchored comparison crop"))
        return false;
    second->setRenderBand(2);
    second->setRenderMode(RasterRenderMode::SingleBand);
    if (!check(verify(viewer, second), "Comparison must use the selected layer's latest rendering"))
        return false;
    placeCanvas(viewer->viewport()->mapToGlobal(QPoint(-90, -70)));
    if (!check(verify(viewer, second)
               && canvas->grab().toImage().pixelColor(5, 5) == QColor(Qt::white),
               "Comparison must paint white outside the exposed viewer, without restricting its movement"))
        return false;
    viewer->centerOn(0, 0);
    placeCanvas(viewer->viewport()->mapToGlobal(QPoint()));
    if (!check(verify(viewer, second)
               && canvas->grab().toImage().pixelColor(5, 5) == QColor(Qt::white),
               "Pixels outside the selected image must also remain white"))
        return false;
    if (!screenshotPath.isEmpty()) {
        comparison.grab().save(screenshotPath);
        host.grab().save(screenshotPath + ".viewer.png");
    }
    host.takeCentralWidget();
    auto *split = new ViewerSplitter;
    host.setCentralWidget(split);
    split->addViewer(viewer);
    auto *right = new ImageViewer;
    right->layerManager()->addLayer(new ImageLayer(firstPath));
    split->addViewer(right);
    split->setSizes({300, 500});
    QApplication::processEvents();
    placeCanvas(viewer->viewport()->mapToGlobal(QPoint(180, 80)));
    if (!check(verify(viewer, second)
               && canvas->grab().toImage().pixelColor(canvas->grab().width() - 5, 50) == QColor(Qt::white),
               "Comparison must reveal only its source split panel, not the adjacent panel"))
        return false;
    split->setSwipeEnabled(true);
    split->setSizes({280, 520});
    QApplication::processEvents();
    placeCanvas(split->widget(0)->mapToGlobal(QPoint(160, 80)));
    if (!check(verify(viewer, second)
               && canvas->grab().toImage().pixelColor(canvas->grab().width() - 5, 50) == QColor(Qt::white),
               "Comparison must clip to the exposed Swipe panel rather than its hidden full-width canvas"))
        return false;
    split->removeViewer(right);
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
    manager->removeLayer(manager->indexOf(second));
    if (!check(combo->count() == 1 && verify(viewer, first),
               "Removing the selected image must select a surviving image without stale pointers"))
        return false;
    manager->removeLayer(manager->indexOf(first));
    if (!check(!combo->isEnabled() && verify(viewer, nullptr) && points->canEdit()
               && points->collection().recordCount() == 1 && QFile::exists(csv.fileName() + ".bak"),
               "Removing all images must leave a white comparison without ending point editing"))
        return false;
    QMainWindow otherHost;
    auto *otherViewer = new ImageViewer;
    otherHost.setCentralWidget(otherViewer);
    otherHost.resize(700, 500);
    otherHost.move(350, 100);
    auto *otherImage = new ImageLayer(secondPath);
    otherViewer->layerManager()->addLayer(otherImage);
    configure(otherImage);
    otherHost.show();
    otherViewer->setZoomPercent(100);
    comparison.setViewer(otherViewer);
    placeCanvas(otherViewer->viewport()->mapToGlobal(QPoint(50, 50)));
    delete host.takeCentralWidget();
    if (!check(combo->count() == 1 && verify(otherViewer, otherImage),
               "Changing viewers must detach the old geometry and image connections"))
        return false;
    delete otherHost.takeCentralWidget();
    QApplication::processEvents();
    const QImage empty = canvas->grab().toImage();
    return check(!combo->isEnabled() && empty.pixelColor(empty.width() / 2, empty.height() / 2) == QColor(Qt::white),
                 "Destroying the current viewer must clear Comparison safely");
}

bool navigatorChecks(const QString &screenshotPath)
{
    QTemporaryDir directory;
    RasterData raster;
    raster.allocate(1000, 600, 3, RasterData::DataType::UInt8);
    for (int band = 0; band < 3; ++band)
        std::memset(raster.rawData().data() + band * 1000 * 600, 40 + 80 * band, 1000 * 600);
    QString error;
    const QString path = directory.filePath("reference.tif");
    if (!directory.isValid() || !TiffWriter::write(path, raster, &error))
        return false;
    QMainWindow host;
    auto *viewer = new ImageViewer;
    host.setCentralWidget(viewer);
    host.resize(640, 450);
    auto *reference = new ImageLayer(path);
    viewer->layerManager()->addLayer(reference);
    RasterRenderStyle style = reference->style().render;
    style.mode = RasterRenderMode::SingleBand;
    style.band = 0;
    style.manualRangeEnabled = true;
    style.manualMin = 0;
    style.manualMax = 255;
    style.tailTrim = false;
    reference->setRenderStyle(style);
    reference->pixmapItem()->setPos(30, 50);
    reference->pixmapItem()->setScale(0.75);
    auto *other = new CanvasLayer;
    viewer->layerManager()->addLayer(other);
    viewer->setCoordinateReferenceImage(reference);
    host.show();
    viewer->setZoomPercent(200);
    viewer->centerOn(400, 250);
    viewer->setFocus();
    QApplication::processEvents();
    NavigatorWindow navigator(&host);
    navigator.setViewer(viewer);
    QWidget *focus = QApplication::focusWidget();
    const QPointF center = viewer->viewCenter();
    const QTransform transform = viewer->viewTransform();
    navigator.show();
    QApplication::processEvents();
    if (!check(navigator.parentWidget() == &host
               && navigator.windowType() == Qt::Tool
               && !navigator.windowFlags().testFlag(Qt::WindowStaysOnTopHint)
               && navigator.testAttribute(Qt::WA_ShowWithoutActivating)
               && navigator.windowFlags().testFlag(Qt::WindowDoesNotAcceptFocus)
               && (QGuiApplication::platformName() == "offscreen"
                   || QApplication::focusWidget() == focus)
               && viewer->layerManager()->activeLayer() == other
               && viewer->viewCenter() == center && viewer->viewTransform() == transform,
               "Navigator must be an owned, nonactivating observer, without changing the active layer or view"))
        return false;
    const QPolygonF expected = reference->pixmapItem()->mapFromScene(
        viewer->mapToScene(viewer->viewport()->rect()));
    if (!check(viewer->visibleReferenceImagePolygon() == expected,
               "Navigator coordinates must account for the reference item's position and scale"))
        return false;
    const auto centerPixel = [&]() {
        const QImage image = navigator.grab().toImage();
        return image.pixelColor(image.width() / 2, image.height() / 2);
    };
    const auto footprint = [&]() {
        const QImage image = navigator.grab().toImage();
        QRect bounds;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor color = image.pixelColor(x, y);
                if (color.red() < 50 && color.green() > 150 && color.blue() > 170)
                    bounds = bounds.united(QRect(x, y, 1, 1));
            }
        }
        return bounds;
    };
    const QColor initial = centerPixel();
    reference->setRenderBand(2);
    QApplication::processEvents();
    if (!check(initial.red() < 80 && centerPixel().red() > 160,
               "Navigator must show the reference layer's current band, not the selected layer or a composite"))
        return false;
    reference->setGammaDeferred(2);
    QEventLoop waitForRender;
    QTimer::singleShot(100, &waitForRender, &QEventLoop::quit);
    waitForRender.exec();
    const QColor rendered = reference->pixmapItem()->pixmap().toImage().pixelColor(500, 300);
    if (!check(std::abs(centerPixel().red() - rendered.red()) <= 1,
               "Deferred rendering must update Navigator only after the reference pixmap is ready"))
        return false;
    int viewChanges = 0;
    QObject::connect(viewer, &ImageViewer::viewChanged, &navigator, [&]() { ++viewChanges; });
    const QPolygonF beforePan = viewer->visibleReferenceImagePolygon();
    const QRect beforePanFootprint = footprint();
    viewer->centerOn(450, 300);
    QApplication::processEvents();
    const QRect afterPanFootprint = footprint();
    if (!check(viewChanges > 0 && viewer->visibleReferenceImagePolygon() != beforePan,
               "Pan must notify observers even without changing zoom"))
        return false;
    if (!check(!beforePanFootprint.isEmpty() && beforePanFootprint != afterPanFootprint
               && std::abs(beforePanFootprint.width() - afterPanFootprint.width()) <= 2,
               "The drawn footprint must move without changing size when panning"))
        return false;
    const QRectF beforeZoom = viewer->visibleReferenceImagePolygon().boundingRect();
    viewer->setZoomPercent(400);
    QApplication::processEvents();
    if (!check(viewer->visibleReferenceImagePolygon().boundingRect().width() < beforeZoom.width(),
               "The viewport footprint must shrink when zoom increases"))
        return false;
    if (!check(footprint().width() < afterPanFootprint.width(),
               "The drawn footprint must also shrink when zoom increases"))
        return false;
    const QPointF stableCenter = viewer->viewCenter();
    navigator.resize(420, 260);
    QApplication::processEvents();
    if (!check(viewer->viewCenter() == stableCenter && close(viewer->zoomPercent(), 400),
               "Resizing Navigator must not resize or navigate the viewer"))
        return false;
    if (!screenshotPath.isEmpty())
        navigator.grab().save(screenshotPath);
    viewer->setCoordinateReferenceImage(nullptr);
    QApplication::processEvents();
    if (!check(viewer->visibleReferenceImagePolygon().isEmpty()
               && navigator.windowTitle() == "Navigator",
               "No reference image must clear Navigator without choosing a replacement"))
        return false;
    viewer->setCoordinateReferenceImage(reference);
    viewer->layerManager()->removeLayer(viewer->layerManager()->indexOf(reference));
    QApplication::processEvents();
    navigator.grab();
    if (!check(navigator.windowTitle() == "Navigator",
               "Deleting the reference image must not leave stale Navigator pointers"))
        return false;
    auto *replacement = new ImageLayer(path);
    viewer->layerManager()->addLayer(replacement);
    viewer->setCoordinateReferenceImage(replacement);
    delete host.takeCentralWidget();
    QApplication::processEvents();
    navigator.grab();
    return check(navigator.windowTitle() == "Navigator",
                 "Destroying the viewer must clear Navigator safely");
}

bool navigatorPanChecks()
{
    QTemporaryDir directory;
    RasterData raster;
    raster.allocate(1000, 600, 1, RasterData::DataType::UInt8);
    raster.rawData().fill(0);
    QString error;
    const QString path = directory.filePath("reference.tif");
    const QString maskPath = directory.filePath("mask.tif");
    if (!directory.isValid() || !TiffWriter::write(path, raster, &error)
        || !TiffWriter::write(maskPath, raster, &error))
        return false;
    QFile csv(directory.filePath("points.csv"));
    if (!csv.open(QIODevice::WriteOnly))
        return false;
    csv.write("x,y_down\n400.5,200.5\n");
    csv.close();
    QMainWindow host;
    auto *viewer = new ImageViewer;
    host.setCentralWidget(viewer);
    host.resize(640, 450);
    auto *reference = new ImageLayer(path);
    auto *manager = viewer->layerManager();
    manager->addLayer(reference);
    reference->pixmapItem()->setPos(30, 50);
    reference->pixmapItem()->setScale(0.75);
    viewer->setCoordinateReferenceImage(reference);
    auto *points = new PointLayer(csv.fileName(), viewer->scene());
    manager->addLayer(points);
    viewer->setPointEditEnabled(true);
    host.show();
    viewer->setZoomPercent(200);
    viewer->centerOn(400, 250);
    NavigatorWindow navigator(&host);
    navigator.setViewer(viewer);
    navigator.show();
    QApplication::processEvents();
    const auto sendMouse = [&](QEvent::Type type, const QPointF &pos,
                               Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, QPointF(navigator.mapToGlobal(pos.toPoint())),
                          button, buttons, Qt::NoModifier);
        QApplication::sendEvent(&navigator, &event);
    };
    const auto handle = [&]() {
        const QSizeF imageSize = reference->pixmapItem()->boundingRect().size();
        const QRectF area = QRectF(navigator.contentsRect()).adjusted(10, 10, -10, -10);
        const QSizeF size = imageSize.scaled(area.size(), Qt::KeepAspectRatio);
        const QPointF corner = area.center() - QPointF(size.width() / 2, size.height() / 2);
        const QPointF point = viewer->visibleReferenceImagePolygon().boundingRect().center();
        return corner + QPointF(point.x() * size.width() / imageSize.width(),
                                 point.y() * size.height() / imageSize.height());
    };
    const auto dragBox = [&](const QPointF &from, const QPointF &to) {
        sendMouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        sendMouse(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
        sendMouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    };
    const QPointF start = handle() + QPointF(10, 5);
    const QPointF center = viewer->viewCenter();
    const QTransform transform = viewer->viewTransform();
    sendMouse(QEvent::MouseMove, start, Qt::NoButton, Qt::NoButton);
    if (!check(navigator.cursor().shape() == Qt::OpenHandCursor,
               "Navigator must reveal a draggable footprint with an open-hand cursor"))
        return false;
    sendMouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    if (!check(viewer->viewCenter() == center && navigator.cursor().shape() == Qt::ClosedHandCursor,
               "Grabbing the footprint away from its center must not jump the view"))
        return false;
    sendMouse(QEvent::MouseMove, start + QPointF(15, 10), Qt::NoButton, Qt::LeftButton);
    if (!check(QLineF(viewer->viewCenter(), center + QPointF(37.5, 25)).length() < 1.1,
               "Navigator pan must map thumbnail movement through the reference item's scale and offset"))
        return false;
    sendMouse(QEvent::MouseMove, start, Qt::NoButton, Qt::LeftButton);
    if (!check(QLineF(viewer->viewCenter(), center).length() < 1.1,
               "Dragging back to the grab position must return to the original area"))
        return false;
    sendMouse(QEvent::MouseButtonRelease, start, Qt::LeftButton, Qt::NoButton);
    const QPointF afterDrag = viewer->viewCenter();
    sendMouse(QEvent::MouseMove, start + QPointF(30, 20), Qt::NoButton, Qt::NoButton);
    dragBox(QPointF(12, 52), QPointF(30, 70));
    sendMouse(QEvent::MouseButtonPress, handle(), Qt::RightButton, Qt::RightButton);
    sendMouse(QEvent::MouseMove, handle() + QPointF(20, 10), Qt::NoButton, Qt::RightButton);
    sendMouse(QEvent::MouseButtonRelease, handle(), Qt::RightButton, Qt::NoButton);
    if (!check(viewer->viewCenter() == afterDrag && viewer->viewTransform() == transform
               && points->canEdit() && points->collection().recordCount() == 1
               && QFile::exists(points->sourcePath() + ".bak"),
               "Release, outside clicks and right-drag must not navigate, zoom or edit point data"))
        return false;
    dragBox(handle(), QPointF(-2000, -2000));
    if (!check(viewer->horizontalScrollBar()->value() == viewer->horizontalScrollBar()->minimum()
               && viewer->verticalScrollBar()->value() == viewer->verticalScrollBar()->minimum()
               && viewer->viewTransform() == transform,
               "Dragging outside Navigator must stop at normal viewer pan limits without changing zoom"))
        return false;
    viewer->centerOn(400, 250);
    const QPointF beforeUngrab = viewer->viewCenter();
    sendMouse(QEvent::MouseButtonPress, handle(), Qt::LeftButton, Qt::LeftButton);
    QEvent ungrab(QEvent::UngrabMouse);
    QApplication::sendEvent(&navigator, &ungrab);
    sendMouse(QEvent::MouseMove, handle() + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    sendMouse(QEvent::MouseButtonRelease, handle(), Qt::LeftButton, Qt::NoButton);
    if (!check(viewer->viewCenter() == beforeUngrab,
               "Losing mouse capture must end Navigator pan without leaving a stuck drag"))
        return false;
    sendMouse(QEvent::MouseButtonPress, handle(), Qt::LeftButton, Qt::LeftButton);
    viewer->setZoomPercent(300);
    const QPointF afterZoom = viewer->viewCenter();
    sendMouse(QEvent::MouseMove, handle() + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    sendMouse(QEvent::MouseButtonRelease, handle(), Qt::LeftButton, Qt::NoButton);
    if (!check(viewer->viewCenter() == afterZoom && close(viewer->zoomPercent(), 300),
               "An external zoom must cancel the old Navigator drag rather than reuse its geometry"))
        return false;
    sendMouse(QEvent::MouseButtonPress, handle(), Qt::LeftButton, Qt::LeftButton);
    navigator.resize(400, 250);
    QApplication::processEvents();
    const QPointF afterResize = viewer->viewCenter();
    sendMouse(QEvent::MouseMove, handle() + QPointF(20, 10), Qt::NoButton, Qt::LeftButton);
    sendMouse(QEvent::MouseButtonRelease, handle(), Qt::LeftButton, Qt::NoButton);
    if (!check(viewer->viewCenter() == afterResize,
               "Resizing Navigator during a drag must cancel it without moving the viewer"))
        return false;
    auto *mask = new ImageLayer(maskPath);
    manager->addLayer(mask);
    if (!viewer->setMaskEditEnabled(true, &error))
        return false;
    viewer->setZoomPercent(200);
    viewer->centerOn(400, 250);
    const QByteArray maskData = mask->rasterData().rawData();
    dragBox(handle(), handle() + QPointF(10, 10));
    if (!check(mask->canEditBinaryMask() && mask->rasterData().rawData() == maskData
               && QFile::exists(maskPath + ".bak") && points->editMode()
               && close(viewer->zoomPercent(), 200),
               "Navigator pan must preserve mask and point edit sessions without painting"))
        return false;
    sendMouse(QEvent::MouseButtonPress, handle(), Qt::LeftButton, Qt::LeftButton);
    viewer->setCoordinateReferenceImage(nullptr);
    const QPointF afterReferenceChange = viewer->viewCenter();
    sendMouse(QEvent::MouseMove, QPointF(150, 100), Qt::NoButton, Qt::LeftButton);
    sendMouse(QEvent::MouseButtonRelease, QPointF(150, 100), Qt::LeftButton, Qt::NoButton);
    if (!check(viewer->viewCenter() == afterReferenceChange
               && navigator.cursor().shape() == Qt::ArrowCursor,
               "Removing the reference during a drag must cancel navigation safely"))
        return false;
    viewer->setCoordinateReferenceImage(reference);
    viewer->setSceneRect(reference->pixmapItem()->sceneBoundingRect());
    viewer->setZoomPercent(20);
    QApplication::processEvents();
    const QPointF fittedCenter = viewer->viewCenter();
    dragBox(handle(), handle() + QPointF(40, 20));
    if (!check(!viewer->canPanReferenceImage() && viewer->viewCenter() == fittedCenter,
               "A view that cannot scroll must not offer Navigator pan"))
        return false;
    viewer->setSceneRect(QRectF());
    host.takeCentralWidget();
    ViewerSplitter split;
    split.addViewer(viewer);
    split.addViewer(new ImageViewer);
    split.resize(800, 500);
    split.show();
    viewer->setZoomPercent(200);
    const QPointF splitCenter = viewer->viewCenter();
    return check(!viewer->canPanReferenceImage()
                 && !viewer->panToReferenceImagePoint(QPointF(100, 100))
                 && viewer->viewCenter() == splitCenter,
                 "Navigator pan must remain unavailable for split viewers");
}

bool navigatorZoomChecks(const QString &screenshotPath)
{
    QTemporaryDir directory;
    RasterData raster;
    raster.allocate(1000, 600, 1, RasterData::DataType::UInt8);
    raster.rawData().fill(0);
    QString error;
    const QString path = directory.filePath("reference.tif");
    if (!directory.isValid() || !TiffWriter::write(path, raster, &error))
        return false;
    QFile csv(directory.filePath("points.csv"));
    if (!csv.open(QIODevice::WriteOnly))
        return false;
    const QByteArray originalCsv = "x,y_down\n400.5,200.5\n";
    csv.write(originalCsv);
    csv.close();
    QMainWindow host;
    auto *viewer = new ImageViewer;
    host.setCentralWidget(viewer);
    host.resize(640, 450);
    auto *manager = viewer->layerManager();
    auto *reference = new ImageLayer(path);
    manager->addLayer(reference);
    auto *points = new PointLayer(csv.fileName(), viewer->scene());
    manager->addLayer(points);
    viewer->setPointEditEnabled(true);
    manager->setActiveLayer(reference);
    if (!viewer->setMaskEditEnabled(true, &error))
        return false;
    host.show();
    NavigatorWindow navigator(&host);
    navigator.setViewer(viewer);
    navigator.show();
    const auto sendMouse = [&](QEvent::Type type, const QPointF &pos,
                               Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, QPointF(navigator.mapToGlobal(pos.toPoint())),
                          button, buttons, Qt::NoModifier);
        QApplication::sendEvent(&navigator, &event);
    };
    const auto box = [&]() {
        const QSizeF imageSize = reference->pixmapItem()->boundingRect().size();
        const QRectF area = QRectF(navigator.contentsRect()).adjusted(10, 10, -10, -10);
        const QSizeF size = imageSize.scaled(area.size(), Qt::KeepAspectRatio);
        const QRectF target(area.center() - QPointF(size.width() / 2, size.height() / 2), size);
        const QRectF visible = viewer->visibleReferenceImagePolygon().boundingRect();
        const QRectF full(target.topLeft() + QPointF(visible.left() * size.width() / imageSize.width(),
                                                     visible.top() * size.height() / imageSize.height()),
                          QSizeF(visible.width() * size.width() / imageSize.width(),
                                 visible.height() * size.height() / imageSize.height()));
        return full.intersected(target);
    };
    const auto corner = [](const QRectF &rect, int index) {
        const QPointF corners[] = {rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
        return corners[index];
    };
    const auto boxCenter = [&]() {
        return reference->pixmapItem()->mapToScene(
            viewer->visibleReferenceImagePolygon().boundingRect().center()
            + reference->pixmapItem()->boundingRect().topLeft());
    };
    const auto reset = [&](double zoom, const QPointF &center) {
        viewer->setZoomPercent(zoom);
        viewer->centerOn(center);
        QApplication::processEvents();
    };
    const auto begin = [&](const QPointF &position) {
        sendMouse(QEvent::MouseMove, position, Qt::NoButton, Qt::NoButton);
        sendMouse(QEvent::MouseButtonPress, position, Qt::LeftButton, Qt::LeftButton);
    };
    const auto finish = [&](const QPointF &position) {
        sendMouse(QEvent::MouseButtonRelease, position, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
    };
    for (int handle = 0; handle < 4; ++handle) {
        reset(200, QPointF(450, 300));
        const QRectF original = box();
        const QPointF position = corner(original, handle);
        const QPointF direction = position - original.center();
        const QPointF center = boxCenter();
        const QPointF viewerCenter = viewer->viewCenter();
        begin(position);
        if (!check(close(viewer->zoomPercent(), 200) && viewer->viewCenter() == viewerCenter
                   && navigator.cursor().shape() == (handle % 2 == 0 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor),
                   "Each Navigator corner must advertise resizing without jumping on press"))
            return false;
        sendMouse(QEvent::MouseMove, position - direction * 0.5, Qt::NoButton, Qt::LeftButton);
        const QRectF smaller = box();
        if (!check(close(viewer->zoomPercent(), 400)
                   && QLineF(center, boxCenter()).length() < 1
                   && close(smaller.width() / smaller.height(), original.width() / original.height())
                   && close(viewer->viewTransform().m11(), viewer->viewTransform().m22()),
                   "Shrinking any corner must zoom in uniformly around the fixed center"))
            return false;
        sendMouse(QEvent::MouseMove, position, Qt::NoButton, Qt::LeftButton);
        if (!check(close(viewer->zoomPercent(), 200),
                   "Returning a resize handle to its starting position must restore the original zoom"))
            return false;
        finish(position + direction * 0.5);
        if (!check(std::abs(viewer->zoomPercent() - 200 / 1.5) < 1e-6
                   && QLineF(center, boxCenter()).length() < 1,
                   "Growing the box must zoom out without moving its center"))
            return false;
    }
    reset(200, QPointF(500, 300));
    QRectF original = box();
    QPointF position = original.bottomRight();
    QPointF direction = position - original.center();
    begin(position);
    sendMouse(QEvent::MouseMove, position - direction * 2, Qt::NoButton, Qt::LeftButton);
    if (!check(close(viewer->zoomPercent(), 6400),
               "Dragging a resize corner through the center must stop at maximum zoom, not invert the box"))
        return false;
    finish(position + direction);
    if (!check(close(viewer->zoomPercent(), 100),
               "A resize gesture must recover naturally from the zoom limit"))
        return false;
    reset(200, QPointF(500, 300));
    original = box();
    position = original.bottomRight();
    direction = position - original.center();
    const QPointF lowZoomCenter = boxCenter();
    begin(position);
    sendMouse(QEvent::MouseMove, position + direction * 10000, Qt::NoButton, Qt::LeftButton);
    QApplication::processEvents();
    if (!check(close(viewer->zoomPercent(), 1)
               && QLineF(lowZoomCenter, boxCenter()).length() < 1,
               "Navigator resize must respect the minimum zoom and screen-pixel centering tolerance"))
        return false;
    sendMouse(QEvent::MouseMove, position - direction * 0.5, Qt::NoButton, Qt::LeftButton);
    QApplication::processEvents();
    if (!check(close(viewer->zoomPercent(), 400)
               && QLineF(lowZoomCenter, boxCenter()).length() < 1,
               "A resize gesture must continue through scrollbar disappearance and reappearance"))
        return false;
    finish(position + direction * 10000);
    original = box();
    position = original.bottomRight();
    direction = position - original.center();
    begin(position);
    finish(position - direction * 0.5);
    if (!check(close(viewer->zoomPercent(), 2),
               "The visible handles must remain usable when the true viewport is larger than the image"))
        return false;
    reset(400, QPointF(100, 100));
    original = box();
    position = original.bottomRight();
    direction = position - original.center();
    const QPointF edgeCenter = boxCenter();
    begin(position);
    finish(position + direction * 20);
    if (!check(QLineF(edgeCenter, boxCenter()).length() < 1.1
               && viewer->zoomPercent() > 100,
               "Zooming out near a scene edge must stop before the fixed center would drift"))
        return false;
    reset(400, QPointF(500, 300));
    viewer->horizontalScrollBar()->setValue(viewer->horizontalScrollBar()->minimum());
    original = box();
    position = original.bottomRight();
    direction = position - original.center();
    const QPointF limitCenter = boxCenter();
    begin(position);
    finish(position + direction * 0.1);
    if (!check(viewer->zoomPercent() <= 400 + 1e-6
               && QLineF(limitCenter, boxCenter()).length() < 1.1,
               "Growing a box already at a pan limit must not jump in the opposite zoom direction"))
        return false;
    reset(200, QPointF(450, 300));
    position = box().bottomRight();
    begin(position);
    QEvent ungrab(QEvent::UngrabMouse);
    QApplication::sendEvent(&navigator, &ungrab);
    finish(position + QPointF(30, 30));
    if (!check(close(viewer->zoomPercent(), 200),
               "Losing mouse capture must cancel resize just as it cancels pan"))
        return false;
    begin(box().bottomRight());
    viewer->setCoordinateReferenceImage(nullptr);
    finish(QPointF(100, 100));
    if (!check(close(viewer->zoomPercent(), 200),
               "Changing the reference image must cancel an in-flight resize"))
        return false;
    viewer->setCoordinateReferenceImage(reference);
    if (!csv.open(QIODevice::ReadOnly))
        return false;
    const QByteArray finalCsv = csv.readAll();
    if (!check(reference->canEditBinaryMask() && reference->rasterData().rawData() == raster.rawData()
               && points->editMode() && finalCsv == originalCsv
               && QFile::exists(path + ".bak") && QFile::exists(csv.fileName() + ".bak"),
               "Navigator zoom must not modify masks, point attributes, selections or their edit backups"))
        return false;
    if (!screenshotPath.isEmpty())
        navigator.grab().save(screenshotPath);
    return true;
}

bool navigatorPointOverlayChecks(const QString &screenshotPath)
{
    QTemporaryDir directory;
    RasterData raster;
    raster.allocate(1000, 600, 1, RasterData::DataType::UInt8);
    raster.rawData().fill(0);
    QString error;
    const QString imagePath = directory.filePath("image.tif");
    QFile csv(directory.filePath("points.csv"));
    if (!directory.isValid() || !TiffWriter::write(imagePath, raster, &error)
        || !csv.open(QIODevice::WriteOnly))
        return false;
    const QByteArray originalCsv = "x,y_down,note\n105,115,No labels in Navigator\n630,340,Another label\n";
    csv.write(originalCsv);
    csv.close();
    QMainWindow host;
    auto *viewer = new ImageViewer;
    host.setCentralWidget(viewer);
    host.resize(640, 450);
    auto *manager = viewer->layerManager();
    auto *reference = new ImageLayer(imagePath);
    manager->addLayer(reference);
    reference->pixmapItem()->setPos(30, 40);
    reference->pixmapItem()->setScale(0.75);
    viewer->setCoordinateReferenceImage(reference);
    viewer->setSceneRect(0, 0, 1000, 600);
    auto *points = new PointLayer(csv.fileName(), viewer->scene());
    manager->addLayer(points);
    points->setColor(QColor("#ff3344"));
    points->setSize(10);
    points->setSymbol(PointSymbol::Circle);
    points->setLabelField("note");
    points->setLabelSize(18);
    viewer->setPointEditEnabled(true);
    host.show();
    viewer->setZoomPercent(200);
    viewer->centerOn(400, 250);
    NavigatorWindow navigator(&host);
    navigator.setViewer(viewer);
    navigator.setPointLayer(points);
    navigator.show();
    QApplication::processEvents();
    const qreal dpr = navigator.devicePixelRatioF();
    const auto patch = [&](const QPointF &position) {
        return navigator.grab().toImage().copy(QRect(
            ((position - QPointF(20, 20)) * dpr).toPoint(), (QSizeF(40, 40) * dpr).toSize()));
    };
    const auto actualViewerSymbol = [&](int index) {
        QPixmap pixmap((QSizeF(40, 40) * dpr).toSize());
        pixmap.setDevicePixelRatio(dpr);
        pixmap.fill(Qt::black);
        QPainter painter(&pixmap);
        painter.translate(20, 20);
        points->m_items.at(index)->paint(&painter, nullptr);
        painter.end();
        return pixmap.toImage();
    };
    const QPointF firstPosition(40, 80);
    const QImage labeled = navigator.grab().toImage();
    if (!check(patch(firstPosition) == actualViewerSymbol(0)
               && navigator.windowTitle().contains("points.csv"),
               "Navigator must draw the viewer's exact point symbol at its reference-image position"))
        return false;
    points->setLabelField("");
    if (!check(navigator.grab().toImage() == labeled,
               "Point labels must never be painted in Navigator"))
        return false;
    const QImage symbolBeforePan = patch(firstPosition);
    viewer->centerOn(450, 300);
    viewer->setZoomPercent(400);
    if (!check(patch(firstPosition) == symbolBeforePan,
               "Point position and screen-sized symbols in Navigator must not change during pan or zoom"))
        return false;
    for (PointSymbol symbol : {PointSymbol::Circle, PointSymbol::Cross}) {
        points->setSymbol(symbol);
        points->setColor(QColor("#28c85a"));
        points->setSize(14);
        points->selectPoint(0);
        const QImage selectedSymbol = actualViewerSymbol(0);
        if (!check(patch(firstPosition) == selectedSymbol,
                   "Navigator must share the viewer's symbol, size, color and selection halo"))
            return false;
        manager->setActiveLayer(reference);
        points->setVisible(false);
        if (!check(patch(firstPosition) == selectedSymbol && points->editMode()
                   && !points->canEdit() && !points->isVisible() && manager->activeLayer() == reference,
                   "Table selection must remain visible without selecting, editing or unhiding its layer"))
            return false;
        manager->setActiveLayer(points);
    }
    PointAttributeTableWindow table(points, viewer, &host);
    table.setAttribute(Qt::WA_DeleteOnClose, false);
    int activations = 0;
    bool closed = false;
    QObject::connect(&table, &PointAttributeTableWindow::activated, &host, [&]() { ++activations; });
    QObject::connect(&table, &PointAttributeTableWindow::closing, &host, [&]() { closed = true; });
    table.show();
    QApplication::processEvents();
    const int beforeActivation = activations;
    QEvent activation(QEvent::WindowActivate);
    QApplication::sendEvent(&table, &activation);
    QEvent deactivation(QEvent::WindowDeactivate);
    QApplication::sendEvent(&table, &deactivation);
    if (!check(activations == beforeActivation + 1 && table.pointLayer() == points
               && table.imageViewer() == viewer && manager->activeLayer() == points,
               "Table activation must identify its layer and viewer without changing selection or edit mode"))
        return false;
    points->addPoint(180, 340);
    const QPointF addedPosition(70, 170);
    const QImage added = patch(addedPosition);
    if (!check(added == actualViewerSymbol(2),
               "Adding a point must invalidate the Navigator overlay"))
        return false;
    QMetaObject::invokeMethod(points, "onPointMoved", Qt::DirectConnection,
                              Q_ARG(int, 0), Q_ARG(QPointF, QPointF(330, 115)));
    const QImage blank = [] (qreal ratio) {
        QPixmap pixmap((QSizeF(40, 40) * ratio).toSize());
        pixmap.setDevicePixelRatio(ratio);
        pixmap.fill(Qt::black);
        return pixmap.toImage();
    }(dpr);
    if (!check(patch(firstPosition) == blank && patch(QPointF(130, 80)) == actualViewerSymbol(0),
               "Moving a point must erase its old Navigator symbol and draw the new position"))
        return false;
    points->selectPoint(2);
    points->deleteSelectedPoints();
    if (!check(patch(addedPosition) == blank,
               "Deleting a point must remove its Navigator symbol"))
        return false;
    if (!screenshotPath.isEmpty())
        navigator.grab().save(screenshotPath);
    navigator.setPointLayer(nullptr);
    if (!check(patch(QPointF(130, 80)) == blank && !navigator.windowTitle().contains("points.csv"),
               "Clearing the table context must remove only the point overlay"))
        return false;
    ImageViewer otherViewer;
    auto *foreign = new PointLayer(csv.fileName(), otherViewer.scene());
    otherViewer.layerManager()->addLayer(foreign);
    navigator.setPointLayer(foreign);
    if (!check(patch(QPointF(130, 80)) == blank && !navigator.windowTitle().contains("points.csv"),
               "Points belonging to another viewer must never appear over the current reference image"))
        return false;
    navigator.setPointLayer(points);
    manager->removeLayer(manager->indexOf(points));
    QApplication::processEvents();
    return check(closed && table.isHidden() && patch(QPointF(130, 80)) == blank
                 && !navigator.windowTitle().contains("points.csv"),
                 "Removing the point layer must close its table and safely clear the overlay");
}

bool pointEditingSelectionChecks()
{
    QTemporaryDir directory;
    const QByteArray original = "x,y_down\n800.5,600.5\n";
    const auto write = [&](const QString &name) {
        QFile file(directory.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(original) == original.size();
    };
    const auto read = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    if (!directory.isValid() || !write("first.csv") || !write("second.csv"))
        return false;

    ImageViewer viewer;
    viewer.resize(600, 400);
    auto *manager = viewer.layerManager();
    RasterData raster;
    raster.allocate(2000, 1500, 1, RasterData::DataType::UInt8);
    for (int row = 0; row < raster.height(); ++row) {
        auto *pixels = reinterpret_cast<quint8 *>(raster.rawData().data()) + row * raster.width();
        for (int col = 0; col < raster.width(); ++col)
            pixels[col] = col < 1000 ? 0 : 1;
    }
    QString error;
    const QString imagePath = directory.filePath("background.tif");
    if (!TiffWriter::write(imagePath, raster, &error))
        return false;
    auto *canvas = new ImageLayer(imagePath);
    canvas->setColorRamp(ColorRamp::Categorical);
    manager->addLayer(canvas);
    auto *first = new PointLayer(directory.filePath("first.csv"), viewer.scene());
    manager->addLayer(first);
    auto *second = new PointLayer(directory.filePath("second.csv"), viewer.scene());
    manager->addLayer(second);
    auto *overlay = new ImageLayer(imagePath);
    overlay->setColorRamp(ColorRamp::Categorical);
    overlay->setOpacity(0.5);
    manager->addLayer(overlay);
    viewer.show();
    viewer.setZoomPercent(100);
    viewer.centerOn(1000, 750);
    QApplication::processEvents();

    const auto click = [&](const QPointF &position) {
        const QPoint pos = viewer.mapFromScene(position);
        mouse(viewer, QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton);
        mouse(viewer, QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
    };
    const QString firstBackup = first->sourcePath() + ".bak";
    const QString secondBackup = second->sourcePath() + ".bak";
    first->addPoint(900, 700);
    if (!check(first->collection().recordCount() == 1,
               "Adding points requires an active edit session"))
        return false;
    manager->setActiveLayer(first);
    viewer.setPointEditEnabled(true);
    click(QPointF(950, 700));
    if (!check(first->canEdit() && first->collection().recordCount() == 2
               && read(firstBackup) == original,
               "Starting an edit session must back up and edit the active layer"))
        return false;

    PointAttributeTableWindow table(first, &viewer);
    QPushButton *deleteButton = nullptr;
    for (auto *button : table.findChildren<QPushButton*>()) {
        if (button->text() == "Delete selected")
            deleteButton = button;
    }
    if (!check(deleteButton && deleteButton->isEnabled(),
               "Table deletion must be available for the selected editable layer"))
        return false;

    // Reject edit events that were queued just before selection moved elsewhere.
    QMetaObject::invokeMethod(first, "onPointMoved", Qt::QueuedConnection,
                              Q_ARG(int, 0), Q_ARG(QPointF, QPointF(300, 400)));
    QMetaObject::invokeMethod(first, "onPointDeleted", Qt::QueuedConnection, Q_ARG(int, 0));
    manager->setActiveLayer(second);
    first->addPoint(900, 700);
    first->deleteSelectedPoints();
    click(QPointF(1050, 750));
    if (!check(first->editMode() && !first->canEdit() && !second->editMode()
               && !viewer.pointEditEnabled() && !viewer.editingPointLayer()
               && !deleteButton->isEnabled()
               && first->collection().recordCount() == 2
               && close(first->collection().points().first().x, 800.5)
               && second->collection().recordCount() == 1
               && read(firstBackup) == original && !QFile::exists(secondBackup)
               && !(first->m_items.first()->flags() & QGraphicsItem::ItemIsMovable)
               && first->m_items.first()->acceptedMouseButtons() == Qt::NoButton,
               "Changing selection must pause edits, preserve the backup and reject queued mutations"))
        return false;

    viewer.setPointEditEnabled(true);
    click(QPointF(1050, 750));
    drag(viewer, QPointF(1050, 750), QPointF(1090, 780));
    QApplication::processEvents();
    if (!check(first->editMode() && second->canEdit()
               && second->collection().recordCount() == 2
               && close(second->collection().points().last().x, 1090)
               && close(second->collection().points().last().yDown, 780)
               && read(secondBackup) == original && read(firstBackup) == original,
               "Point editing through transparent and opaque image pixels must retain independent sessions and backups"))
        return false;

    manager->setActiveLayer(first);
    if (!check(viewer.pointEditEnabled() && viewer.editingPointLayer() == first
               && deleteButton->isEnabled()
               && (first->m_items.first()->flags() & QGraphicsItem::ItemIsMovable),
               "Reselecting an edited layer must resume without restarting its backup"))
        return false;
    // The higher, inactive layer has a point in the same position.
    drag(viewer, QPointF(800.5, 600.5), QPointF(840.5, 630.5));
    QApplication::processEvents();
    if (!check(close(first->collection().points().first().x, 840.5)
               && close(second->collection().points().first().x, 800.5)
               && read(firstBackup) == original,
               "Only the selected layer may receive a drag, even with overlapping point layers"))
        return false;
    first->selectPoint(1);
    first->deleteSelectedPoints();
    if (!check(first->collection().recordCount() == 1,
               "The active edit session must still support deletion"))
        return false;
    first->cancelEdit();
    if (!check(!first->editMode() && !viewer.pointEditEnabled()
               && read(first->sourcePath()) == original && !QFile::exists(firstBackup)
               && second->editMode() && QFile::exists(secondBackup),
               "Canceling the active session must restore only its own CSV"))
        return false;

    manager->setActiveLayer(canvas);
    viewer.setPointEditEnabled(false);
    click(QPointF(1000, 800));
    if (!check(!viewer.pointEditEnabled() && second->editMode()
               && second->collection().recordCount() == 2 && QFile::exists(secondBackup),
               "Selecting an image must neither edit nor finish a paused point session"))
        return false;
    manager->setActiveLayer(second);
    viewer.setPointEditEnabled(false);
    if (!check(!second->editMode() && !viewer.pointEditEnabled()
               && !QFile::exists(secondBackup) && second->collection().recordCount() == 2,
               "Explicitly finishing editing must remove its backup without undoing changes"))
        return false;
    viewer.setPointEditEnabled(true);
    manager->removeLayer(manager->indexOf(second));
    return check(!QFile::exists(secondBackup) && !viewer.pointEditEnabled(),
                 "Removing the edited layer must clean up without a stale editing target");
}

bool maskEditingSelectionChecks()
{
    QTemporaryDir directory;
    QString error;
    const auto writeMask = [&](const QString &name) {
        RasterData raster;
        raster.allocate(160, 120, 1, RasterData::DataType::UInt8);
        raster.rawData().fill(0);
        return TiffWriter::write(directory.filePath(name), raster, &error);
    };
    const auto read = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    if (!directory.isValid() || !writeMask("first.tif") || !writeMask("second.tif"))
        return false;
    ImageViewer viewer;
    viewer.resize(600, 400);
    auto *manager = viewer.layerManager();
    auto *first = new ImageLayer(directory.filePath("first.tif"));
    auto *second = new ImageLayer(directory.filePath("second.tif"));
    first->setColorRamp(ColorRamp::Categorical);
    second->setColorRamp(ColorRamp::Categorical);
    manager->addLayer(first);
    manager->addLayer(second);
    viewer.show();
    viewer.setZoomPercent(200);
    viewer.centerOn(80, 60);
    viewer.setMaskBrushSize(1);
    QApplication::processEvents();
    const QString firstBackup = first->sourcePath() + ".bak";
    const QString secondBackup = second->sourcePath() + ".bak";
    const QByteArray firstOriginal = read(first->sourcePath());
    const QByteArray secondOriginal = read(second->sourcePath());
    const auto click = [&](const QPointF &position, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        const QPoint pos = viewer.mapFromScene(position);
        for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, QPointF(pos), QPointF(viewer.viewport()->mapToGlobal(pos)),
                              Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                              modifiers);
            QApplication::sendEvent(viewer.viewport(), &event);
        }
        QApplication::processEvents();
    };
    manager->setActiveLayer(first);
    if (!check(viewer.setMaskEditEnabled(true, &error) && first->canEditBinaryMask()
               && read(firstBackup) == firstOriginal,
               "Starting mask editing must back up the selected mask"))
        return false;
    mouse(viewer, QEvent::MouseButtonPress, viewer.mapFromScene(QPointF(20.5, 20.5)),
          Qt::LeftButton, Qt::LeftButton);
    mouse(viewer, QEvent::MouseMove, viewer.mapFromScene(QPointF(30.5, 20.5)),
          Qt::NoButton, Qt::LeftButton);
    manager->setActiveLayer(second);
    mouse(viewer, QEvent::MouseMove, viewer.mapFromScene(QPointF(40.5, 20.5)),
          Qt::NoButton, Qt::LeftButton);
    mouse(viewer, QEvent::MouseButtonRelease, viewer.mapFromScene(QPointF(40.5, 20.5)),
          Qt::LeftButton, Qt::NoButton);
    const RasterData savedFirst = TiffReader::load(first->sourcePath(), &error);
    int count = -1;
    if (!check(first->binaryMaskEditMode() && !first->canEditBinaryMask()
               && !viewer.maskEditEnabled() && !viewer.editingMaskLayer()
               && !second->binaryMaskEditMode() && !QFile::exists(secondBackup)
               && savedFirst.sample(0, 20, 20) == 255
               && savedFirst.sample(0, 20, 40) == 0
               && !first->paintBinaryMaskAtScenePos(QPointF(40.5, 40.5), 1, false)
               && !first->invertBinaryMask(&count, &error) && count == 0
               && !first->invertConnectedBinaryMaskRegionAtScenePos(QPointF(20.5, 20.5), &count, &error)
               && first->rasterData().sample(0, 40, 40) == 0
               && read(firstBackup) == firstOriginal && read(second->sourcePath()) == secondOriginal,
               "Selection must save the old stroke, pause its session and reject edits on the inactive mask"))
        return false;
    click(QPointF(70.5, 60.5));
    if (!check(read(second->sourcePath()) == secondOriginal,
               "A newly selected mask must not inherit editing"))
        return false;
    if (!viewer.setMaskEditEnabled(true, &error))
        return false;
    click(QPointF(70.5, 60.5), Qt::ShiftModifier);
    if (!check(second->rasterData().sample(0, 60, 70) == 255
               && second->rasterData().sample(0, 40, 50) == 0
               && read(secondBackup) == secondOriginal,
               "A new mask session must not inherit another layer's line anchor"))
        return false;
    manager->setActiveLayer(first);
    click(QPointF(110.5, 80.5), Qt::ShiftModifier);
    if (!check(viewer.maskEditEnabled() && viewer.editingMaskLayer() == first
               && first->rasterData().sample(0, 80, 110) == 255
               && first->rasterData().sample(0, 50, 70) == 0
               && first->rasterData().sample(0, 60, 70) == 0
               && second->binaryMaskEditMode() && !second->canEditBinaryMask()
               && read(firstBackup) == firstOriginal,
               "Reselecting a mask must resume its session without joining strokes across selections"))
        return false;
    QFile csv(directory.filePath("points.csv"));
    if (!csv.open(QIODevice::WriteOnly))
        return false;
    csv.write("x,y_down\n10.5,10.5\n");
    csv.close();
    auto *points = new PointLayer(csv.fileName(), viewer.scene());
    manager->addLayer(points);
    viewer.setPointEditEnabled(true);
    click(QPointF(80.5, 50.5));
    if (!check(points->canEdit() && points->collection().recordCount() == 2
               && first->binaryMaskEditMode() && second->binaryMaskEditMode()
               && !viewer.maskEditEnabled() && !viewer.editingMaskLayer(),
               "Point editing must pause mask sessions rather than finalize them"))
        return false;
    manager->setActiveLayer(first);
    if (!check(viewer.maskEditEnabled() && !viewer.pointEditEnabled()
               && points->editMode() && !points->canEdit()
               && first->invertConnectedBinaryMaskRegionAtScenePos(QPointF(20.5, 20.5), &count, &error)
               && count > 0 && first->saveBinaryMask(&error)
               && viewer.cancelMaskEdit(&error)
               && !first->binaryMaskEditMode() && !viewer.maskEditEnabled()
               && read(first->sourcePath()) == firstOriginal && !QFile::exists(firstBackup)
               && second->binaryMaskEditMode() && QFile::exists(secondBackup)
               && points->editMode(),
               "Canceling a mask session must restore only that mask and preserve all other sessions"))
        return false;
    manager->setActiveLayer(second);
    if (!viewer.setMaskEditEnabled(false, &error))
        return false;
    if (!check(!second->binaryMaskEditMode() && !QFile::exists(secondBackup)
               && TiffReader::load(second->sourcePath(), &error).sample(0, 60, 70) == 255,
               "Finishing the selected mask session must retain changes and remove only its backup"))
        return false;
    if (!viewer.setMaskEditEnabled(true, &error))
        return false;
    manager->removeLayer(manager->indexOf(second));
    return check(!viewer.maskEditEnabled() && !QFile::exists(secondBackup) && points->editMode(),
                 "Removing a mask must not leave an editing target or close a paused point session");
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

bool imageHitGeometryChecks()
{
    QTemporaryDir directory;
    RasterData raster;
    raster.allocate(64, 48, 1, RasterData::DataType::UInt8);
    raster.rawData().fill(100);
    QString error;
    const QString backgroundPath = directory.filePath("background.tif");
    const QString overlayPath = directory.filePath("overlay.tif");
    if (!directory.isValid() || !TiffWriter::write(backgroundPath, raster, &error))
        return false;
    for (int row = 0; row < raster.height(); ++row) {
        auto *pixels = reinterpret_cast<quint8 *>(raster.rawData().data()) + row * raster.width();
        for (int col = 0; col < raster.width(); ++col)
            pixels[col] = ((row + col) % 3) * 100;
    }
    if (!TiffWriter::write(overlayPath, raster, &error))
        return false;

    ImageViewer viewer;
    auto *background = new ImageLayer(backgroundPath);
    background->setManualRange(true, 0, 255);
    viewer.layerManager()->addLayer(background);
    auto *overlay = new ImageLayer(overlayPath);
    ImageLayerStyle style;
    style.render.colorRamp = ColorRamp::ThreeColors;
    style.render.manualRangeEnabled = true;
    style.render.manualMin = 50;
    style.render.manualMax = 150;
    style.render.belowRangeColor = QColor(0, 114, 178, 0);
    style.render.withinRangeColor = QColor(213, 94, 0, 128);
    style.render.aboveRangeColor = QColor(0, 158, 115);
    overlay->setStyle(style);
    viewer.layerManager()->addLayer(overlay);
    const auto geometryIsSimple = [&]() {
        auto *item = overlay->pixmapItem();
        return item && item->shapeMode() == QGraphicsPixmapItem::BoundingRectShape
            && item->shape().elementCount() == 5
            && item->contains(QPointF(0.5, 0.5))
            && item->contains(QPointF(1.5, 0.5))
            && item->contains(QPointF(2.5, 0.5))
            && !item->contains(QPointF(-0.5, 0.5))
            && !item->contains(QPointF(64.5, 0.5))
            && item->opaqueArea().isEmpty()
            && !background->pixmapItem()->isObscuredBy(item);
    };
    for (ImageBlendMode mode : {ImageBlendMode::Normal, ImageBlendMode::Multiply,
                               ImageBlendMode::Maximum}) {
        for (double opacity : {0.0, 0.5, 1.0}) {
            overlay->setBlendMode(mode);
            overlay->setOpacity(opacity);
            if (!check(geometryIsSimple(),
                       "Fragmented transparency must retain constant-size hit geometry without obscuring lower layers"))
                return false;
            QImage expected(64, 48, QImage::Format_ARGB32_Premultiplied);
            expected.fill(Qt::white);
            {
                QPainter painter(&expected);
                painter.drawPixmap(0, 0, background->pixmapItem()->pixmap());
                painter.setOpacity(opacity);
                painter.setCompositionMode(mode == ImageBlendMode::Multiply
                    ? QPainter::CompositionMode_Multiply
                    : mode == ImageBlendMode::Maximum ? QPainter::CompositionMode_Lighten
                                                     : QPainter::CompositionMode_SourceOver);
                painter.drawPixmap(0, 0, overlay->pixmapItem()->pixmap());
            }
            QImage actual(expected.size(), expected.format());
            actual.fill(Qt::white);
            {
                QPainter painter(&actual);
                viewer.scene()->render(&painter, QRectF(0, 0, 64, 48),
                                       QRectF(0, 0, 64, 48), Qt::IgnoreAspectRatio);
            }
            if (!check(actual == expected,
                       "Cheap image hit testing must preserve every composited pixel, including partial alpha, opacity and blend modes"))
                return false;
        }
    }
    overlay->setColorRamp(ColorRamp::Categorical);
    if (!check(geometryIsSimple() && overlay->reloadFromDisk(&error) && geometryIsSimple(),
               "Style changes and reloading must preserve cheap hit testing"))
        return false;
    overlay->pixmapItem()->setOffset(3, 4);
    return check(overlay->pixmapItem()->contains(QPointF(3.5, 4.5))
                 && !overlay->pixmapItem()->contains(QPointF(0.5, 0.5))
                 && overlay->pixmapItem()->opaqueArea().isEmpty(),
                 "Rectangular hit testing must respect the pixmap offset");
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
    if (!autoloadContextMenuChecks())
        return 48;
    if (!layerInsertionChecks())
        return 47;
    if (!comparisonLayerNameChecks())
        return 46;
    if (!comparisonWindowChecks(argc > 1 ? QString::fromLocal8Bit(argv[1]) + ".comparison.png" : QString()))
        return 45;
    if (!navigatorChecks(argc > 1 ? QString::fromLocal8Bit(argv[1]) + ".navigator.png" : QString()))
        return 41;
    if (!navigatorPanChecks())
        return 42;
    if (!navigatorZoomChecks(argc > 1 ? QString::fromLocal8Bit(argv[1]) + ".navigator-zoom.png" : QString()))
        return 43;
    if (!navigatorPointOverlayChecks(argc > 1 ? QString::fromLocal8Bit(argv[1]) + ".navigator-points.png" : QString()))
        return 44;
    if (!pointEditingSelectionChecks())
        return 39;
    if (!maskEditingSelectionChecks())
        return 40;
    if (!attributeTableZoomChecks())
        return 38;
    if (!pointLabelPrecisionChecks())
        return 37;
    if (!categoricalTransparencyChecks())
        return 36;
    if (!imageHitGeometryChecks())
        return 49;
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
