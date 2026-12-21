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

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "collectionstylefile.h"
#include "project.h"

#include <QMainWindow>
#include <QMap>
#include <QMetaObject>
#include <QPointer>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHash>
#include <QList>
#include <QSet>
#include <QByteArray>
#include <QVector>

class QCloseEvent;
class QCheckBox;
class QEvent;
class QFileSystemWatcher;
class CollectionGraphDialog;
class ProjectFileSystemModel;
class ImageLayer;
class ImageViewer;
class MeasurementRadiusControl;
class NavigatorWindow;
class ComparisonWindow;
class HistogramDock;
class Layer;
class LayerManager;
class LayersDock;
class QTableWidget;
class QToolButton;
class QComboBox;
class QDoubleSpinBox;
class QFrame;
class QLabel;
class QModelIndex;
class QPushButton;
class QProgressBar;
class QAbstractProxyModel;
class QSlider;
class QSpinBox;
class PointLayer;
class PointAttributeTableWindow;
class PreviewDock;
class QTimer;

struct PixelInfo;
struct CursorCoordinateInfo;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void newProject();
    void openProject();
    void closeProject();
    void saveProjectAs();
    void saveProjectAsCleanCopy();
    void cleanProject();
    void editProjectDescription();
    void createProjectReport();
    void importLegacyHspProject();
    void importLegacyJpegs();
    void openImage();
    void importRaw();
    void extractRawData();
    void registerCollection();
    void checkCollections();
    void showCollectionGraph();
    void onProjectTreeDoubleClicked(const QModelIndex &index);
    void onProjectTreeContextMenu(const QPoint &position);
    void onWorkspaceTabContextMenu(const QPoint &position);
    void onWorkspaceTabCloseRequested(int index);
    void onWorkspaceTabChanged(int index);
    void onLayerSelectionChanged(int index);
    void onEditPointsToggled(bool enabled);
    void onCancelEditTriggered();
    void onEditMaskToggled(bool enabled);
    void onInvertMaskTriggered();
    void onCancelMaskEditTriggered();
    void onPointSelectionChanged();
    void onProjectTreeItemClicked(const QModelIndex &index);
    void splitViewer();
    void onNavigatorToggled(bool checked);
    void onComparisonWindowToggled(bool checked);
    void resetWindowLayout();
    void onSyncSplitViewsToggled(bool checked);
    void onSyncSplitZoomToggled(bool checked);
    void onActiveViewerChanged(ImageViewer *viewer);
    void createPointsCsv();
    void createPointGrid();
    void selectPointsByMask();
    void configurePointFastPreviewLimit();
    void createMaskTiff();
    void buildMetadataRules();
    void importHspCameraConfig();
    void validateImageMetadata();
    void validateCollectionMetadata();
    void showAboutDialog();
    void showInteractionShortcutsDialog();
    void createProjectFromExample();

private:
    struct ProjectExplorerViewState
    {
        QStringList expandedPaths;
        QString topPath;
        QString topGroupId;
    };

    void openImageAtPath(const QString &filePath);
    void openProjectFileWithDefaultApp(const QString &filePath);
    bool loadImageIntoViewer(ImageViewer *viewer, const QString &filePath,
                             bool showWarning = true,
                             bool showProgress = true);
    void loadProject(const Project &project);
    void closeCurrentProject();
    void beginStatusProgress(const QString &message, int maximum = 0);
    void updateStatusProgress(const QString &message, int value = -1);
    void endStatusProgress(const QString &message = QString(),
                           int timeoutMs = 0);
    void saveApplicationState();
    void restoreApplicationState();
    void saveProjectSession();
    void restoreProjectSession();
    QString projectRelativePath(const QString &absolutePath) const;
    QString projectAbsolutePath(const QString &relativePath) const;
    QString projectFileMarksPath() const;
    QString projectExplorerStatePath() const;
    void loadProjectFileMarks();
    void saveProjectFileMarks() const;
    void loadProjectExplorerState();
    void saveProjectExplorerState() const;
    void clearProjectFileMarks();
    bool projectFileMarkHitTest(const QPoint &position,
                                QModelIndex *rowIndex = nullptr) const;
    void toggleProjectFileMark(const QString &path);
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool canOpenDroppedProject() const;
    void openDroppedProject(const QString &rootPath);
    void updateProjectExplorer();
    void updateProjectHeader();
    void updateProjectActions();
    ImageViewer *currentImageViewer() const;
    QString selectedProjectPath() const;
    void updateCoordinateStatus(const CursorCoordinateInfo &info);
    void updateCoordinateReferenceControl(ImageViewer *viewer);
    void updatePropertiesTable(const PixelInfo &info);
    void updatePropertiesForPointLayer(PointLayer *layer);
    void clearPropertiesTable();
    void configureDockSizing();
    void configureViewer(ImageViewer *viewer);
    void updateActiveViewerIndicators();
    void updateSyncControls(ImageViewer *viewer);
    void updateNavigator(ImageViewer *viewer);
    void updateComparisonWindow(ImageViewer *viewer);
    void updateNavigatorPointLayer();
    bool confirmNavigatorCloseForMode(const QString &mode);
    void closeOtherWorkspaceTabs(int preservedIndex);
    void closeAllWorkspaceTabs();
    void createProjectFolder();
    bool editCollectionAtPath(const QString &collectionDirectory);
    bool unregisterCollectionAtPath(const QString &collectionDirectory);
    void openAttributeTable(PointLayer *layer);
    void closeAttributeTables();
    ImageViewer *viewerForLayer(PointLayer *layer) const;
    bool copyDroppedFiles(const QList<QUrl> &urls,
                          const QString &destinationDirectory);
    bool validateRawImage(const QString &rawPath,
                          const QString &registryPath = {});
    Collection collectionForPath(const QString &path) const;
    bool isEditableMaskLayer(ImageLayer *layer) const;
    void updateMaskEditControls(ImageViewer *viewer);
    ImageLayer *createStyledImageLayer(const QString &path);
    PointLayer *createStyledPointLayer(const QString &path,
                                       ImageViewer *viewer);
    void refreshReloadableArtifactWatchers();
    void scheduleArtifactReload(const QString &path, int delayMs = 500);
    void reloadArtifactFromDisk(const QString &path);
    void refreshProjectExplorerCountWatchers();
    void scheduleProjectExplorerCountRefresh(const QString &path);
    void flushProjectExplorerCountRefreshes();
    void reloadViewerLayers(ImageViewer *viewer);
    bool canAutoloadViewer(ImageViewer *viewer) const;
    void autoloadViewerLayers(ImageViewer *viewer);
    QList<Layer*> reloadableLayersForPath(const QString &path) const;
    void setHistogramLayer(Layer *layer);
    void createViewerEmptyState();
    void updateViewerEmptyState();
    void resetProjectExplorerToFileSystemRoot();
    void refreshProjectExplorerRootIndex();
    void expandProjectExplorerGroups();
    ProjectExplorerViewState projectExplorerViewState() const;
    void restoreProjectExplorerViewState(
        const ProjectExplorerViewState &state);
    void rememberProjectExplorerGroupExpansion(
        const QModelIndex &index,
        bool expanded);
    void updateProjectExplorerStarredEmptyMessage();
    void updateMaskBrushControls(ImageViewer *viewer);
    void updateMeasurementCircleControl(ImageViewer *viewer);
    void createMaskTiffInCollection(
        const Collection &initialCollection = {});
    QModelIndex projectSourceIndex(const QModelIndex &index) const;
    QModelIndex projectProxyIndex(const QModelIndex &index) const;
    QString projectPathFromIndex(const QModelIndex &index) const;

    Ui::MainWindow *ui;
    ProjectFileSystemModel *m_projectFileSystemModel = nullptr;
    QAbstractProxyModel *m_projectSortProxy = nullptr;
    QFileSystemWatcher *m_artifactWatcher = nullptr;
    QFileSystemWatcher *m_projectExplorerCountWatcher = nullptr;
    QTimer *m_projectExplorerCountRefreshTimer = nullptr;
    Project m_project;
    QMap<QString, QWidget *> m_openImageTabs;
    LayersDock *m_layersDock = nullptr;
    HistogramDock *m_histogramDock = nullptr;
    PreviewDock *m_previewDock = nullptr;
    QToolButton *m_newFolderButton = nullptr;
    QToolButton *m_unstarAllButton = nullptr;
    QPushButton *m_collectionGraphButton = nullptr;
    QPushButton *m_checkCollectionsButton = nullptr;
    QCheckBox *m_starredOnlyCheck = nullptr;
    QLabel *m_projectStarredEmptyLabel = nullptr;
    QWidget *m_projectHeaderWidget = nullptr;
    QLabel *m_projectDescriptionLabel = nullptr;
    QLabel *m_projectPathLabel = nullptr;
    QComboBox *m_projectSortCombo = nullptr;
    QDoubleSpinBox *m_zoomPercentSpin = nullptr;
    QCheckBox *m_syncZoomCheck = nullptr;
    QCheckBox *m_swipeCheck = nullptr;
    MeasurementRadiusControl *m_measurementRadiusControl = nullptr;
    NavigatorWindow *m_navigatorWindow = nullptr;
    ComparisonWindow *m_comparisonWindow = nullptr;
    QSlider *m_maskBrushSlider = nullptr;
    QSpinBox *m_maskBrushSpin = nullptr;
    QWidget *m_viewerEmptyState = nullptr;
    QLabel *m_viewerEmptyTitle = nullptr;
    QLabel *m_viewerEmptyBody = nullptr;
    QFrame *m_viewerQuickRule = nullptr;
    QLabel *m_viewerQuickTitle = nullptr;
    QLabel *m_viewerQuickBody = nullptr;
    QLabel *m_viewerShortcutsTitle = nullptr;
    QLabel *m_viewerShortcutsBody = nullptr;
    QLabel *m_coordinateReferenceLabel = nullptr;
    QComboBox *m_coordinateReferenceCombo = nullptr;
    QLabel *m_coordinateStatusLabel = nullptr;
    QProgressBar *m_statusProgressBar = nullptr;
    QStringList m_recentProjects;
    QPointer<PointLayer> m_currentPointLayer;
    QMetaObject::Connection m_pointLayerConnection;
    QMetaObject::Connection m_pointCollectionConnection;
    QPointer<ImageViewer> m_activeViewer;
    QPointer<CollectionGraphDialog> m_collectionGraphDialog;
    QHash<PointLayer*, QPointer<PointAttributeTableWindow>> m_attributeTables;
    QPointer<PointAttributeTableWindow> m_navigatorAttributeTable;
    QMetaObject::Connection m_histogramStyleConnection;
    QMetaObject::Connection m_histogramDataConnection;
    QMetaObject::Connection m_histogramMaskEditConnection;
    QByteArray m_defaultWindowState;
    bool m_resetLayoutPending = false;
    bool m_projectDropPending = false;
    QHash<QString, int> m_pendingReloadAttempts;
    QSet<QString> m_scheduledArtifactReloads;
    QSet<QString> m_pendingProjectExplorerCountRefreshes;
    QVector<QPointer<ImageLayer>> m_coordinateReferenceImages;
    CollectionStyleData m_copiedCollectionStyle;
    QString m_copiedCollectionStyleKind;
    QString m_copiedCollectionStyleSource;
    QSet<QString> m_projectFileMarks;
    QHash<QString, bool> m_projectExplorerGroupExpansion;
    void addToRecentProjects(const QString &path);
    void updateRecentProjectsMenu();
};

#endif // MAINWINDOW_H
