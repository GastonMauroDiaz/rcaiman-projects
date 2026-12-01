// SPDX-License-Identifier: GPL-3.0-or-later

#include "collectiongraphdialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QPen>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>

namespace {
bool writeCollection(const QDir &root, const QString &name, const QByteArray &contract)
{
    if (!root.mkdir(name))
        return false;
    QFile file(root.filePath(name + "/collection.yaml"));
    const QByteArray contents = "schema_version: 2\n" + contract;
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QGraphicsPathItem *node(QGraphicsScene *scene, const QString &name)
{
    for (QGraphicsItem *item : scene->items()) {
        if (QFileInfo(item->data(0).toString()).fileName() == name)
            return qgraphicsitem_cast<QGraphicsPathItem*>(item);
    }
    return nullptr;
}

QGraphicsPathItem *edgeFrom(QGraphicsScene *scene, QGraphicsPathItem *source, const QColor &color)
{
    for (QGraphicsItem *item : scene->items()) {
        auto *path = qgraphicsitem_cast<QGraphicsPathItem*>(item);
        if (!path || path->zValue() >= source->zValue() || path->pen().color() != color)
            continue;
        const auto start = path->path().elementAt(0);
        if (source->boundingRect().contains(QPointF(start.x, start.y)))
            return path;
    }
    return nullptr;
}

bool shareRun(const QPainterPath &first, const QPainterPath &second)
{
    for (int i = 1; i < first.elementCount(); ++i) {
        const auto a = first.elementAt(i - 1);
        const auto b = first.elementAt(i);
        for (int j = 1; j < second.elementCount(); ++j) {
            const auto c = second.elementAt(j - 1);
            const auto d = second.elementAt(j);
            if (a.y == b.y && c.y == d.y && a.y == c.y
                && qMin(qMax(a.x, b.x), qMax(c.x, d.x)) > qMax(qMin(a.x, b.x), qMin(c.x, d.x)))
                return true;
            if (a.x == b.x && c.x == d.x && a.x == c.x
                && qMin(qMax(a.y, b.y), qMax(c.y, d.y)) > qMax(qMin(a.y, b.y), qMin(c.y, d.y)))
                return true;
        }
    }
    return false;
}

bool check(bool condition, const char *message)
{
    if (!condition)
        qCritical() << message;
    return condition;
}
}

int runCollectionGraphTests(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QTemporaryDir temp;
    const QDir root(temp.path());
    if (!temp.isValid()
        || !writeCollection(root, "img_l0", "class: preprocessed_image_collection\n")
        || !writeCollection(root, "img_l1", "class: preprocessed_image_collection\nprevious_level: img_l0\n")
        || !writeCollection(root, "img_l2", "class: preprocessed_image_collection\nprevious_level: img_l1\n")
        || !writeCollection(root, "pts", "class: point_collection\nimage_frame: img_l0\n")
        || !writeCollection(root, "sun_mark", "class: point_collection\nimage_frame: img_l0\n")
        || !writeCollection(root, "seg", "class: segmentation_collection\nimage_frame: img_l0\nbuilt_from: [pts]\n")
        || !writeCollection(root, "notes", "class: other\n"))
        return 1;

    CollectionGraphDialog graph(temp.path());
    auto *scene = graph.findChild<QGraphicsScene*>();
    auto *mode = graph.findChild<QComboBox*>();
    auto *seg = node(scene, "seg");
    auto *pts = node(scene, "pts");
    auto *sun = node(scene, "sun_mark");
    auto *frame = node(scene, "img_l0");
    auto *other = node(scene, "notes");
    if (!check(seg && pts && sun && frame && other && mode, "Expected collection nodes and build mode"))
        return 2;

    auto *segFrame = edgeFrom(scene, seg, Qt::black);
    auto *ptsFrame = edgeFrom(scene, pts, Qt::black);
    auto *sunFrame = edgeFrom(scene, sun, Qt::black);
    mode->setCurrentText("All");
    auto *build = edgeFrom(scene, seg, QColor("#ff5500"));
    if (!check(segFrame && ptsFrame && sunFrame && build, "Expected image-frame and provenance arrows"))
        return 3;
    const QPainterPath segRoute = segFrame->path();
    const QPainterPath buildRoute = build->path();
    const QColor fullPts = pts->brush().color();
    const QColor fullFrame = frame->brush().color();
    const QColor fullOther = other->brush().color();
    if (!check(!shareRun(segRoute, ptsFrame->path()) && !shareRun(segRoute, sunFrame->path())
               && !shareRun(ptsFrame->path(), sunFrame->path()), "Aligned edges must use separate lanes"))
        return 4;

    seg->setSelected(true);
    if (!check(build->isVisible() && build->opacity() == 1 && segFrame->opacity() == 1
               && ptsFrame->opacity() < 1 && sunFrame->opacity() < 1
               && pts->brush().color() == fullPts && frame->brush().color() == fullFrame
               && other->brush().color() != fullOther, "Focus must emphasize only direct visible relations"))
        return 5;
    mode->setCurrentText("Hidden");
    if (!check(!build->isVisible() && pts->brush().color() != fullPts
               && segFrame->path() == segRoute, "Hidden provenance cannot affect focus or routing"))
        return 6;
    mode->setCurrentText("Selected");
    if (!check(build->isVisible() && build->path() == buildRoute && pts->brush().color() == fullPts,
               "Selected provenance must return without changing lanes"))
        return 7;

    graph.refreshGraph();
    seg = node(scene, "seg");
    segFrame = seg ? edgeFrom(scene, seg, Qt::black) : nullptr;
    if (!check(segFrame && seg->isSelected() && segFrame->path() == segRoute,
               "Refresh must preserve selection and deterministic routing"))
        return 8;
    scene->clearSelection();
    other = node(scene, "notes");
    if (!check(other && other->brush().color() == fullOther, "Clearing focus must restore the full graph"))
        return 9;

    for (const QString &buildMode : {QStringLiteral("Selected"), QStringLiteral("All"),
                                     QStringLiteral("Hidden")}) {
        for (int closeMethod = 0; closeMethod < 3; ++closeMethod) {
            auto *closing = new CollectionGraphDialog(temp.path());
            closing->setAttribute(Qt::WA_DeleteOnClose);
            closing->show();
            auto *closingScene = closing->findChild<QGraphicsScene*>();
            closing->findChild<QComboBox*>()->setCurrentText(buildMode);
            node(closingScene, "pts")->setSelected(true);
            closingScene->clearSelection();
            node(closingScene, "seg")->setSelected(true);
            QPointer<CollectionGraphDialog> guard(closing);
            if (closeMethod == 0) {
                closing->close();
            } else if (closeMethod == 1) {
                for (auto *button : closing->findChildren<QPushButton*>()) {
                    if (button->text().contains("Close"))
                        button->click();
                }
            } else {
                delete closing;
            }
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            if (!check(guard.isNull(), "Closing a selected graph must safely destroy its scene"))
                return 10;
        }
    }
    return 0;
}
