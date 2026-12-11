// SPDX-License-Identifier: GPL-3.0-or-later
//
// Copyright (C) 2026 GASTON MAURO DIAZ
//
// This file is part of rcaiman-projects.
//
// rcaiman-projects is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// rcaiman-projects is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with rcaiman-projects. If not, see <https://www.gnu.org/licenses/>.
//
// Part of the rcaiman suite.

#include "layersdock.h"
#include "layermanager.h"
#include "layer.h"
#include "layerpropertieswidget.h"
#include "imagelayer.h"
#include "pointlayer.h"
#include "pointcollection.h"
#include "collectionautoload.h"
#include "project.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QDir>
#include <QDesktopServices>
#include <QDragMoveEvent>
#include <QGroupBox>
#include <QIcon>
#include <QItemSelectionModel>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QStyle>
#include <QTimer>
#include <QUrl>

#include <algorithm>

namespace {
QString pointCsvContractMessage(const QString &errorMessage)
{
    return QStringLiteral(
        "This file is not a valid point CSV for rcaiman-projects.\n\n"
        "Point CSV contract:\n"
        "- The file must be a .csv file.\n"
        "- The first two columns must be x,y_down.\n"
        "- Quoted headers such as \"x\",\"y_down\" are accepted.\n"
        "- x and y_down values must be numeric.\n"
        "- Extra columns are allowed and are loaded as attributes.\n"
        "- Empty CSV files are allowed if they contain a valid header.\n\n"
        "Parser error:\n%1").arg(errorMessage);
}

bool validatePointCsvForLayer(QWidget *parent,
                              const QString &path,
                              const QString &title)
{
    QString errorMessage;
    const PointCollection collection =
        PointCollection::load(path, &errorMessage);
    if (collection.isValid())
        return true;

    QMessageBox::warning(parent, title,
                         pointCsvContractMessage(errorMessage));
    return false;
}

Collection collectionForPath(const QString &projectPath, const QString &path)
{
    if (projectPath.isEmpty() || path.isEmpty())
        return {};

    const QString absolute = QFileInfo(path).isDir()
        ? QFileInfo(path).absoluteFilePath()
        : QFileInfo(path).absolutePath();
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
    const QVector<Collection> collections =
        Project::discoverCollections(projectPath);
    for (const Collection &collection : collections) {
        if (QDir::cleanPath(collection.dirPath).compare(
                QDir::cleanPath(absolute), sensitivity) == 0) {
            return collection;
        }
    }
    return {};
}

ImageLayer *createStyledImageLayer(const QString &path,
                                   const QString &projectPath)
{
    auto *layer = new ImageLayer(path);
    if (layer->rasterData().isNull())
        return layer;

    const Collection collection = collectionForPath(projectPath, path);
    if (!collection.collectionClass.isEmpty()) {
        CollectionStyleResolver styleResolver;
        layer->setStyle(styleResolver.imageStyle(
            collection, layer->rasterData()));
    }
    return layer;
}

PointLayer *createStyledPointLayer(const QString &path,
                                   const QString &projectPath,
                                   QGraphicsScene *scene)
{
    auto *layer = new PointLayer(path, scene);
    if (!layer->collection().isValid())
        return layer;

    const Collection collection = collectionForPath(projectPath, path);
    if (collection.collectionClass == "point_collection") {
        CollectionStyleResolver styleResolver;
        layer->setStyle(styleResolver.pointStyle(
            collection, layer->collection().recordCount()));
    }
    return layer;
}

class LayerListWidget : public QListWidget
{
public:
    using QListWidget::QListWidget;

    void setPlaceholderText(const QString &text)
    {
        if (m_placeholderText == text)
            return;
        m_placeholderText = text;
        viewport()->update();
    }

protected:
    void startDrag(Qt::DropActions supportedActions) override
    {
        if (selectedItems().size() > 1)
            return;
        QListWidget::startDrag(supportedActions);
    }

    void paintEvent(QPaintEvent *event) override
    {
        QListWidget::paintEvent(event);
        if (count() > 0 || m_placeholderText.isEmpty())
            return;

        QPainter painter(viewport());
        painter.setPen(QColor(125, 132, 142));
        painter.drawText(
            viewport()->rect().adjusted(18, 18, -18, -18),
            Qt::AlignCenter | Qt::TextWordWrap,
            m_placeholderText);
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        QListWidget::dragMoveEvent(event);
        if (dropIndicatorPosition() == QAbstractItemView::OnItem)
            event->ignore();
    }

    void dropEvent(QDropEvent *event) override
    {
        if (dropIndicatorPosition() == QAbstractItemView::OnItem) {
            event->ignore();
            return;
        }
        QListWidget::dropEvent(event);
    }

private:
    QString m_placeholderText;
};
}

LayersDock::LayersDock(QWidget *parent)
    : QWidget(parent)
{
    setAcceptDrops(true);
    setObjectName("LayersDock");

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(4);

    m_listWidget = new LayerListWidget(this);
    m_listWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_listWidget->setIconSize(QSize(18, 18));
    m_listWidget->setDragDropMode(QAbstractItemView::InternalMove);
    m_listWidget->setDefaultDropAction(Qt::MoveAction);
    m_listWidget->setDragDropOverwriteMode(false);
    m_listWidget->setDropIndicatorShown(true);
    m_listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    mainLayout->addWidget(m_listWidget);

    auto *btnLayout = new QHBoxLayout();
    auto *addLayerBtn = new QPushButton("Add TIFF...", this);
    auto *addPointsBtn = new QPushButton("Add CSV...", this);
    auto *removeBtn = new QPushButton("Remove", this);
    removeBtn->setStyleSheet(
        "QPushButton {"
        "  background-color: #b94a48;"
        "  color: white;"
        "  border: 1px solid #983b39;"
        "  padding: 3px 8px;"
        "}"
        "QPushButton:hover { background-color: #c95754; }"
        "QPushButton:pressed { background-color: #983b39; }"
        "QPushButton:disabled {"
        "  background-color: #d8b2b1;"
        "  color: #f4e8e8;"
        "  border-color: #c99a99;"
        "}");
    btnLayout->addWidget(addLayerBtn);
    btnLayout->addWidget(addPointsBtn);
    btnLayout->addWidget(removeBtn);
    mainLayout->addLayout(btnLayout);

    auto *orderLayout = new QHBoxLayout();
    auto *upBtn = new QPushButton(this);
    upBtn->setIcon(style()->standardIcon(QStyle::SP_ArrowUp));
    upBtn->setToolTip("Move layer up");
    auto *downBtn = new QPushButton(this);
    downBtn->setIcon(style()->standardIcon(QStyle::SP_ArrowDown));
    downBtn->setToolTip("Move layer down");
    upBtn->setFixedWidth(30);
    downBtn->setFixedWidth(30);

    m_openTableBtn = new QPushButton("Open table", this);
    m_openTableBtn->setEnabled(false);
    m_openTableBtn->setToolTip(
        "Open the attribute table for the selected point layer.\n"
        "You can also double-click the layer.");

    // Flicker controls
    m_flickerBtn = new QPushButton("Flicker", this);
    m_flickerBtn->setCheckable(true);
    m_flickerBtn->setEnabled(false);

    m_flickerSpeed = new QDoubleSpinBox(this);
    m_flickerSpeed->setRange(0.1, 10.0);
    m_flickerSpeed->setSingleStep(0.1);
    m_flickerSpeed->setValue(0.5);
    m_flickerSpeed->setSuffix(" s");
    m_flickerSpeed->setEnabled(false);

    orderLayout->addWidget(upBtn);
    orderLayout->addWidget(downBtn);
    orderLayout->addWidget(m_openTableBtn);
    orderLayout->addWidget(m_flickerBtn);
    orderLayout->addWidget(m_flickerSpeed);
    mainLayout->addLayout(orderLayout);

    auto *propertiesGroup = new QGroupBox("Layer style", this);
    auto *propertiesLayout = new QVBoxLayout(propertiesGroup);
    propertiesLayout->setContentsMargins(4, 4, 4, 4);
    m_propertiesWidget = new LayerPropertiesWidget(propertiesGroup);
    propertiesLayout->addWidget(m_propertiesWidget);
    mainLayout->addWidget(propertiesGroup);

    connect(addLayerBtn, &QPushButton::clicked, this, [this]() {
        if (!m_manager) return;
        const QString filePath = QFileDialog::getOpenFileName(
            this, "Add TIFF",
            m_projectPath,
            "TIFF files (*.tif *.tiff)");
        if (filePath.isEmpty()) return;
        auto *layer = createStyledImageLayer(filePath, m_projectPath);
        if (layer->rasterData().isNull()) {
            delete layer;
            QMessageBox::warning(this, "Add TIFF", "Could not load TIFF.");
            return;
        }
        m_manager->addLayer(layer);
    });

    connect(addPointsBtn, &QPushButton::clicked, this, [this]() {
        addPointLayer();
    });
    connect(removeBtn, &QPushButton::clicked, this, &LayersDock::removeLayer);
    connect(upBtn, &QPushButton::clicked, this, &LayersDock::moveUp);
    connect(downBtn, &QPushButton::clicked, this, &LayersDock::moveDown);
    connect(m_openTableBtn, &QPushButton::clicked, this, [this]() {
        if (!m_manager)
            return;
        auto *pointLayer = qobject_cast<PointLayer*>(
            m_manager->layerAt(m_listWidget->currentRow()));
        if (pointLayer && !pointLayer->usesAggregateRendering())
            emit pointAttributeTableRequested(pointLayer);
    });

    connect(m_listWidget, &QListWidget::currentRowChanged,
            this, &LayersDock::updateActiveLayerFromUi);
    connect(m_listWidget, &QListWidget::currentRowChanged,
            this, &LayersDock::onCurrentRowChanged);
    connect(m_listWidget, &QListWidget::itemChanged,
            this, &LayersDock::onItemChanged);
    connect(m_listWidget, &QListWidget::itemDoubleClicked,
            this, [this](QListWidgetItem *item) {
                if (!m_manager || !item)
                    return;
                const int row = m_listWidget->row(item);
                if (auto *pointLayer =
                        qobject_cast<PointLayer*>(m_manager->layerAt(row))) {
                    if (!pointLayer->usesAggregateRendering())
                        emit pointAttributeTableRequested(pointLayer);
                }
            });
    connect(m_listWidget->model(), &QAbstractItemModel::rowsMoved,
            this, &LayersDock::onRowsMoved);
    connect(m_listWidget, &QWidget::customContextMenuRequested,
            this, &LayersDock::onLayerContextMenuRequested);

    connect(m_flickerBtn, &QPushButton::toggled,
            this, &LayersDock::onFlickerToggled);
    connect(m_flickerSpeed, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &LayersDock::onFlickerSpeedChanged);
}

void LayersDock::setProjectPath(const QString &path)
{
    m_projectPath = path;
}

void LayersDock::setLayerManager(LayerManager *manager)
{
    if (m_manager) {
        for (int i = 0; i < m_manager->layerCount(); ++i) {
            if (Layer *layer = m_manager->layerAt(i))
                disconnect(layer, nullptr, this, nullptr);
        }
        disconnect(m_manager, nullptr, this, nullptr);
    }

    // Disconnect tracked layer
    if (m_trackedLayer) {
        disconnect(m_trackedFlickerConnection);
        m_trackedLayer = nullptr;
    }
    if (m_propertiesWidget)
        m_propertiesWidget->setLayer(nullptr);

    m_manager = manager;

    if (m_manager) {
        connect(m_manager, &LayerManager::layersChanged,
                this, &LayersDock::updateList);
    }

    updateList();
}

void LayersDock::updateList()
{
    m_updatingList = true;
    m_listWidget->blockSignals(true);
    m_listWidget->clear();

    if (!m_manager)
    {
        if (auto *list = dynamic_cast<LayerListWidget*>(m_listWidget)) {
            list->setPlaceholderText(
                "Open a TIFF to start a viewer.");
        }
        m_updatingList = false;
        m_listWidget->blockSignals(false);
        m_openTableBtn->setEnabled(false);
        if (m_propertiesWidget)
            m_propertiesWidget->setLayer(nullptr);
        return;
    }

    if (auto *list = dynamic_cast<LayerListWidget*>(m_listWidget)) {
        list->setPlaceholderText(
            "Use Add TIFF... or Add CSV..., or drag files here.");
    }

    for (int i = 0; i < m_manager->layerCount(); ++i) {
        Layer *layer = m_manager->layerAt(i);
        auto *item = new QListWidgetItem(layerDisplayName(layer));
        item->setIcon(pointLayerIcon(layer));
        item->setToolTip(layerToolTip(layer));
        item->setFlags(
            item->flags()
            | Qt::ItemIsUserCheckable
            | Qt::ItemIsDragEnabled
            | Qt::ItemIsDropEnabled);
        item->setCheckState(layer->isVisible() ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, i);
        m_listWidget->addItem(item);

        if (auto *points = qobject_cast<PointLayer*>(layer)) {
            QFont font = item->font();
            font.setItalic(points->editMode());
            item->setFont(font);
            connect(points, &PointLayer::editStateChanged,
                    this, &LayersDock::onLayerStyleChanged,
                    Qt::UniqueConnection);
            connect(layer, &Layer::styleChanged,
                    this, &LayersDock::onLayerStyleChanged,
                    Qt::UniqueConnection);
            connect(qobject_cast<PointLayer*>(layer),
                    &PointLayer::collectionChanged,
                    this,
                    &LayersDock::onLayerStyleChanged,
                    Qt::UniqueConnection);
        }
        if (auto *image = qobject_cast<ImageLayer*>(layer)) {
            QFont font = item->font();
            font.setItalic(image->binaryMaskEditMode());
            item->setFont(font);
            connect(image, &ImageLayer::binaryMaskEditModeChanged,
                    this, &LayersDock::onLayerStyleChanged,
                    Qt::UniqueConnection);
        }
        connect(layer, &Layer::visibilityChanged,
                this, &LayersDock::onLayerVisibilityChanged,
                Qt::UniqueConnection);
    }

    if (m_manager->activeLayer()) {
        const int idx = m_manager->indexOf(m_manager->activeLayer());
        if (idx >= 0)
            m_listWidget->setCurrentRow(idx);
    }

    m_updatingList = false;
    m_listWidget->blockSignals(false);

    // Update flicker controls for the active layer
    const int currentRow = m_listWidget->currentRow();
    onCurrentRowChanged(currentRow);
    if (currentRow >= 0)
        emit activeLayerChanged(currentRow);
}

void LayersDock::onLayerStyleChanged()
{
    if (!m_manager)
        return;

    auto *layer = qobject_cast<Layer*>(sender());
    const int index = m_manager->indexOf(layer);
    if (index < 0)
        return;

    updateLayerListItem(index);
}

void LayersDock::onLayerVisibilityChanged(bool visible)
{
    if (!m_manager || m_updatingList)
        return;

    auto *layer = qobject_cast<Layer*>(sender());
    const int index = m_manager->indexOf(layer);
    if (index < 0)
        return;

    if (QListWidgetItem *item = m_listWidget->item(index)) {
        m_listWidget->blockSignals(true);
        item->setCheckState(visible ? Qt::Checked : Qt::Unchecked);
        m_listWidget->blockSignals(false);
    }
}

void LayersDock::onLayerContextMenuRequested(const QPoint &position)
{
    if (!m_manager)
        return;

    QListWidgetItem *item = m_listWidget->itemAt(position);
    if (!item)
        return;

    const int row = m_listWidget->row(item);
    if (row < 0 || row >= m_manager->layerCount())
        return;

    const bool preserveSelection = item->isSelected();
    m_listWidget->setCurrentItem(
        item,
        preserveSelection
            ? QItemSelectionModel::NoUpdate
            : QItemSelectionModel::ClearAndSelect);
    Layer *layer = m_manager->layerAt(row);
    if (!layer)
        return;

    const QVector<int> selectedRows = selectedLayerRows();

    const QFileInfo sourceInfo(layer->sourcePath());
    const bool hasSource = !sourceInfo.absoluteFilePath().isEmpty()
        && sourceInfo.exists();

    QMenu menu(this);
    QAction *removeAction = menu.addAction(
        selectedRows.size() > 1 ? "Remove selected layers" : "Remove");
    menu.addSeparator();
    QAction *openDefaultAction =
        menu.addAction("Open with default app");
    QAction *showInFolderAction =
        menu.addAction("Show in folder");
    openDefaultAction->setEnabled(hasSource && sourceInfo.isFile());
    showInFolderAction->setEnabled(hasSource);

    QAction *selected =
        menu.exec(m_listWidget->viewport()->mapToGlobal(position));
    if (!selected)
        return;

    if (selected == removeAction) {
        removeLayer();
        return;
    }

    if (selected == openDefaultAction) {
        if (!QDesktopServices::openUrl(
                QUrl::fromLocalFile(sourceInfo.absoluteFilePath()))) {
            QMessageBox::warning(
                this, "Open with default app",
                "The selected layer source could not be opened.");
        }
        return;
    }

    if (selected == showInFolderAction) {
#ifdef Q_OS_WIN
        const QString path = QDir::toNativeSeparators(
            sourceInfo.absoluteFilePath());
        const QStringList arguments = sourceInfo.isDir()
            ? QStringList{path}
            : QStringList{QStringLiteral("/select,%1").arg(path)};
        if (!QProcess::startDetached(
                QStringLiteral("explorer.exe"), arguments)) {
            QMessageBox::warning(
                this, "Show in folder",
                "The selected layer source could not be shown.");
        }
#else
        const QString folderPath = sourceInfo.isDir()
            ? sourceInfo.absoluteFilePath()
            : sourceInfo.absoluteDir().absolutePath();
        if (!QDesktopServices::openUrl(
                QUrl::fromLocalFile(folderPath))) {
            QMessageBox::warning(
                this, "Show in folder",
                "The selected layer source could not be shown.");
        }
#endif
    }
}

QString LayersDock::layerDisplayName(const Layer *layer) const
{
    if (!layer)
        return {};

    QString name = layer->name();
    const QFileInfo sourceInfo(layer->sourcePath());
    const QString fileName = sourceInfo.fileName();
    if (m_manager && !fileName.isEmpty()) {
#ifdef Q_OS_WIN
        const Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
        const Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
        int matchingFileNames = 0;
        for (int i = 0; i < m_manager->layerCount(); ++i) {
            const Layer *candidate = m_manager->layerAt(i);
            if (!candidate)
                continue;
            const QString candidateFileName =
                QFileInfo(candidate->sourcePath()).fileName();
            if (candidateFileName.compare(fileName, sensitivity) == 0)
                ++matchingFileNames;
        }

        if (matchingFileNames > 1) {
            const QString folderName = sourceInfo.dir().dirName();
            if (!folderName.isEmpty())
                name = QStringLiteral("%1/%2").arg(folderName, fileName);
        }
    }

    const auto *pointLayer = qobject_cast<const PointLayer*>(layer);
    if (pointLayer && pointLayer->usesAggregateRendering())
        name += QStringLiteral(" (fast preview)");
    return name;
}

QString LayersDock::layerToolTip(const Layer *layer) const
{
    if (!layer)
        return {};

    const auto *pointLayer = qobject_cast<const PointLayer*>(layer);
    if (pointLayer && pointLayer->usesAggregateRendering()) {
        return QStringLiteral(
            "Dense point layer shown as a fast preview.\n"
            "The CSV still contains all points.\n"
            "Interactive point editing, box selection, labels, and the "
            "attribute table are disabled to keep pan and zoom responsive.\n"
            "Fast preview limit used: %1 points.\n\n"
            "%2").arg(pointLayer->fastPreviewLimit())
                 .arg(layer->sourcePath());
    }

    return layer->sourcePath();
}

void LayersDock::updateLayerListItem(int index)
{
    if (!m_manager || !m_listWidget || index < 0
        || index >= m_manager->layerCount()) {
        return;
    }

    Layer *layer = m_manager->layerAt(index);
    QListWidgetItem *item = m_listWidget->item(index);
    if (!layer || !item)
        return;

    item->setText(layerDisplayName(layer));
    item->setIcon(pointLayerIcon(layer));
    item->setToolTip(layerToolTip(layer));
    QFont font = item->font();
    const auto *points = qobject_cast<PointLayer*>(layer);
    const auto *image = qobject_cast<ImageLayer*>(layer);
    font.setItalic((points && points->editMode())
                   || (image && image->binaryMaskEditMode()));
    item->setFont(font);
}

QIcon LayersDock::pointLayerIcon(const Layer *layer) const
{
    const auto *pointLayer = qobject_cast<const PointLayer*>(layer);
    if (!pointLayer)
        return {};

    constexpr int iconSize = 18;
    QPixmap pixmap(iconSize, iconSize);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const PointLayerStyle style = pointLayer->style();
    const QPointF center(iconSize / 2.0, iconSize / 2.0);
    if (style.symbol == PointSymbol::Circle) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(style.color);
        painter.drawEllipse(center, 5.0, 5.0);
    } else {
        QPen pen(style.color, 3.0, Qt::SolidLine, Qt::RoundCap);
        painter.setPen(pen);
        painter.drawLine(QPointF(3.5, center.y()),
                         QPointF(iconSize - 3.5, center.y()));
        painter.drawLine(QPointF(center.x(), 3.5),
                         QPointF(center.x(), iconSize - 3.5));
    }

    return QIcon(pixmap);
}

QVector<int> LayersDock::selectedLayerRows() const
{
    QVector<int> rows;
    if (!m_listWidget)
        return rows;

    for (QListWidgetItem *item : m_listWidget->selectedItems()) {
        const int row = m_listWidget->row(item);
        if (row >= 0 && !rows.contains(row))
            rows.append(row);
    }

    std::sort(rows.begin(), rows.end());
    return rows;
}

void LayersDock::updateActiveLayerFromUi(int row)
{
    if (m_updatingList)
        return;

    if (!m_manager)
        return;

    const int count = m_manager->layerCount();
    if (row < 0 || row >= count) {
        emit activeLayerChanged(-1);
        return;
    }

    emit activeLayerChanged(row);
}

void LayersDock::onItemChanged(QListWidgetItem *item)
{
    if (m_updatingList || !m_manager)
        return;

    const int index = m_listWidget->row(item);
    if (index < 0 || index >= m_manager->layerCount())
        return;

    const bool visible = (item->checkState() == Qt::Checked);
    m_manager->setVisibility(index, visible);
}

void LayersDock::addPointLayer()
{
    if (!m_manager)
        return;

    const QString filePath = QFileDialog::getOpenFileName(
        this, "Add CSV",
        m_projectPath,
        "CSV files (*.csv)");
    if (filePath.isEmpty())
        return;

    if (!validatePointCsvForLayer(this, filePath, "Add CSV"))
        return;

    auto *layer = createStyledPointLayer(
        filePath, m_projectPath, m_manager->scene());
    m_manager->addLayer(layer);
}

void LayersDock::removeLayer()
{
    if (!m_manager)
        return;

    QVector<int> rows = selectedLayerRows();
    if (rows.isEmpty()) {
        const int currentRow = m_listWidget->currentRow();
        if (currentRow >= 0)
            rows.append(currentRow);
    }

    rows.erase(std::remove_if(rows.begin(), rows.end(), [this](int row) {
        return row < 0 || row >= m_manager->layerCount();
    }), rows.end());

    if (rows.isEmpty())
        return;

    for (const int row : rows) {
        Layer *layer = m_manager->layerAt(row);
        if (layer && layer->flickerEnabled())
            layer->setFlickerEnabled(false);
    }

    if (m_trackedLayer) {
        disconnect(m_trackedFlickerConnection);
        m_trackedLayer = nullptr;
    }
    if (m_propertiesWidget)
        m_propertiesWidget->setLayer(nullptr);
    m_openTableBtn->setEnabled(false);
    m_flickerBtn->blockSignals(true);
    m_flickerBtn->setChecked(false);
    m_flickerBtn->setEnabled(false);
    m_flickerBtn->blockSignals(false);
    m_flickerSpeed->setEnabled(false);

    m_manager->removeLayers(rows);
}

void LayersDock::moveUp()
{
    if (!m_manager)
        return;

    const int currentRow = m_listWidget->currentRow();
    if (currentRow > 0 && currentRow < m_manager->layerCount()) {
        m_manager->moveUp(currentRow);
        m_listWidget->setCurrentRow(currentRow - 1);
    }
}

void LayersDock::moveDown()
{
    if (!m_manager)
        return;

    const int currentRow = m_listWidget->currentRow();
    if (currentRow >= 0 && currentRow < m_manager->layerCount() - 1) {
        m_manager->moveDown(currentRow);
        m_listWidget->setCurrentRow(currentRow + 1);
    }
}

void LayersDock::onRowsMoved(
    const QModelIndex &sourceParent,
    int sourceStart,
    int sourceEnd,
    const QModelIndex &destinationParent,
    int destinationRow)
{
    Q_UNUSED(sourceParent);
    Q_UNUSED(destinationParent);
    if (m_updatingList || !m_manager || sourceStart != sourceEnd)
        return;

    const int target = destinationRow > sourceStart
        ? destinationRow - 1 : destinationRow;
    QPointer<LayerManager> manager = m_manager;
    QTimer::singleShot(0, this, [manager, sourceStart, target]() {
        if (manager)
            manager->moveLayer(sourceStart, target);
    });
}

// --- Flicker ---

void LayersDock::onCurrentRowChanged(int row)
{
    // Disconnect previous tracked layer
    if (m_trackedLayer) {
        disconnect(m_trackedFlickerConnection);
        m_trackedLayer = nullptr;
    }

    if (!m_manager || row < 0 || row >= m_manager->layerCount()) {
        m_openTableBtn->setEnabled(false);
        m_flickerBtn->setEnabled(false);
        m_flickerSpeed->setEnabled(false);
        m_flickerBtn->setChecked(false);
        if (m_propertiesWidget)
            m_propertiesWidget->setLayer(nullptr);
        return;
    }

    Layer *layer = m_manager->layerAt(row);
    auto *pointLayer = qobject_cast<PointLayer*>(layer);
    m_openTableBtn->setEnabled(
        pointLayer && !pointLayer->usesAggregateRendering());
    m_openTableBtn->setToolTip(
        pointLayer && pointLayer->usesAggregateRendering()
            ? QStringLiteral(
                  "Attribute table is disabled in fast preview mode.")
            : QStringLiteral(
                  "Open the attribute table for the selected point layer.\n"
                  "You can also double-click the layer."));
    m_trackedLayer = layer;
    if (m_propertiesWidget)
        m_propertiesWidget->setLayer(layer);

    // Connect to flickerChanged to sync button state
    m_trackedFlickerConnection =
        connect(layer, &Layer::flickerChanged, this, [this](bool enabled) {
            m_flickerBtn->blockSignals(true);
            m_flickerBtn->setChecked(enabled);
            m_flickerBtn->blockSignals(false);
        });

    // Update controls to match current layer state
    m_flickerBtn->blockSignals(true);
    m_flickerBtn->setChecked(layer->flickerEnabled());
    m_flickerBtn->setEnabled(true);
    m_flickerBtn->blockSignals(false);

    m_flickerSpeed->blockSignals(true);
    m_flickerSpeed->setEnabled(true);
    // Read current interval from layer (stored in seconds by default 0.5)
    // We don't have a getter for the interval value, but defaults are fine
    m_flickerSpeed->blockSignals(false);
}

void LayersDock::onFlickerToggled(bool checked)
{
    if (!m_trackedLayer)
        return;

    m_trackedLayer->setFlickerEnabled(checked);
}

void LayersDock::onFlickerSpeedChanged(double seconds)
{
    if (!m_trackedLayer)
        return;

    m_trackedLayer->setFlickerInterval(seconds);
}

// --- Drag & Drop ---

static bool fileNameIsAcceptable(const QString &suffix)
{
    const QStringList imgExts = {"tif", "tiff", "png", "jpg", "jpeg", "bmp"};
    const QStringList csvExts = {"csv"};
    return imgExts.contains(suffix) || csvExts.contains(suffix);
}

void LayersDock::dragEnterEvent(QDragEnterEvent *event)
{
    if (!m_manager || !event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }

    for (const QUrl &url : event->mimeData()->urls()) {
        const QString suffix = QFileInfo(url.toLocalFile()).suffix().toLower();
        if (fileNameIsAcceptable(suffix)) {
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

void LayersDock::dropEvent(QDropEvent *event)
{
    if (!m_manager || !event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }

    for (const QUrl &url : event->mimeData()->urls()) {
        const QString path = url.toLocalFile();
        if (path.isEmpty())
            continue;

        const QString suffix = QFileInfo(path).suffix().toLower();

        if (fileNameIsAcceptable(suffix)) {
            if (suffix == "csv") {
                if (!validatePointCsvForLayer(this, path, "Add CSV"))
                    continue;
                auto *layer = createStyledPointLayer(
                    path, m_projectPath, m_manager->scene());
                m_manager->addLayer(layer);
            } else {
                auto *imgLayer = createStyledImageLayer(path, m_projectPath);
                if (imgLayer->rasterData().isNull()) {
                    delete imgLayer;
                    continue;
                }
                m_manager->addLayer(imgLayer);
            }
        }
    }
    event->acceptProposedAction();
}
