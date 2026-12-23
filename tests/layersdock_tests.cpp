// SPDX-License-Identifier: GPL-3.0-or-later

#include "../layersdock.h"
#include "../layermanager.h"
#include "../imagelayer.h"
#include "../pointlayer.h"
#include "../tiffwriter.h"

#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QGraphicsScene>
#include <QListWidget>
#include <QTemporaryDir>

namespace {
bool check(bool condition, const char *message)
{
    if (!condition)
        qCritical() << message;
    return condition;
}

bool layerListChecks(bool editing)
{
    QTemporaryDir directory;
    QFile csv(directory.filePath("points.csv"));
    const QByteArray contents("x,y_down,error\n1.5,2.5,0.1234\n");
    if (!directory.isValid() || !csv.open(QIODevice::WriteOnly)
        || csv.write(contents) != contents.size()) {
        return false;
    }
    csv.close();
    RasterData raster;
    raster.allocate(8, 6, 1, RasterData::DataType::UInt8);
    raster.rawData().fill(10);
    QString error;
    const QString imagePath = directory.filePath("image.tif");
    if (!TiffWriter::write(imagePath, raster, &error))
        return false;

    QGraphicsScene scene;
    LayerManager manager;
    manager.attachToScene(&scene);
    LayersDock dock;
    dock.setLayerManager(&manager);
    QObject::connect(&dock, &LayersDock::activeLayerChanged, &manager,
        [&](int row) { manager.setActiveLayer(manager.layerAt(row)); });
    auto *list = dock.findChild<QListWidget*>();
    if (!check(list != nullptr, "The layer list must exist"))
        return false;

    auto *hidden = new ImageLayer(imagePath);
    hidden->setVisible(false);
    manager.addLayer(hidden);
    auto *points = new PointLayer(csv.fileName(), &scene);
    manager.addLayer(points);
    points->setLabelField("error");
    points->setEditMode(editing);
    if (points->editMode() != editing)
        return false;

    int listChanges = 0;
    int visibilityChanges = 0;
    QObject::connect(&manager, &LayerManager::layersChanged,
        [&]() { ++listChanges; });
    QObject::connect(points, &Layer::visibilityChanged,
        [&]() { ++visibilityChanges; });
    QObject::connect(hidden, &Layer::visibilityChanged,
        [&]() { ++visibilityChanges; });
    const auto matches = [&]() {
        if (list->count() != manager.layerCount())
            return false;
        for (int i = 0; i < manager.layerCount(); ++i) {
            Layer *layer = manager.layerAt(i);
            auto *item = list->item(i);
            if (item->text() != manager.displayName(layer)
                || (item->checkState() == Qt::Checked) != layer->isVisible()) {
                return false;
            }
        }
        return list->currentRow() == manager.indexOf(manager.activeLayer());
    };

    // Deactivating points during insertion used to update a stale hidden row.
    auto *image = new ImageLayer(imagePath);
    manager.addLayer(image);
    if (!check(listChanges == 1 && visibilityChanges == 0
               && points->isVisible() && !hidden->isVisible()
               && points->editMode() == editing && !points->canEdit()
               && manager.activeLayer() == image && matches()
               && list->item(manager.indexOf(points))->font().italic() == editing,
               "Inserting above active points must not re-enter the list or change visibility")) {
        return false;
    }

    list->setCurrentRow(manager.indexOf(points));
    if (!check(points->canEdit() == editing,
               "Selecting points must restore their existing editing state"))
        return false;
    points->setColor(Qt::cyan);
    points->setSymbol(PointSymbol::Cross);
    if (!check(listChanges == 1 && visibilityChanges == 0 && matches(),
               "Point style updates must not be interpreted as visibility edits")) {
        return false;
    }

    auto *incremental = new ImageLayer(imagePath);
    incremental->setVisible(false);
    if (!manager.insertLayer(1, incremental, false))
        return false;
    manager.moveLayer(manager.indexOf(points), manager.layerCount() - 1);
    if (!check(listChanges == 3 && visibilityChanges == 0
               && manager.activeLayer() == points && points->canEdit() == editing && matches(),
               "Insertion and reordering must preserve the active points and visibility")) {
        return false;
    }

    list->item(manager.indexOf(hidden))->setCheckState(Qt::Checked);
    if (!check(hidden->isVisible() && visibilityChanges == 1 && matches(),
               "User checkbox edits must still change layer visibility")) {
        return false;
    }
    manager.removeLayer(manager.indexOf(points));
    return check(matches() && visibilityChanges == 1,
                 "Removing active points must leave a consistent layer list");
}
}

int runLayersDockTests(int argc, char *argv[])
{
    QApplication app(argc, argv);
    if (!layerListChecks(false) || !layerListChecks(true))
        return 1;
    qInfo() << "Layer dock regression checks passed";
    return 0;
}
