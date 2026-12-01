// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QSplitter>

class ImageViewer;

class ViewerSplitter : public QSplitter
{
    Q_OBJECT

public:
    explicit ViewerSplitter(QWidget *parent = nullptr);

    static ViewerSplitter *forViewer(const ImageViewer *viewer);
    ImageViewer *viewerAt(int index) const;
    int indexOfViewer(const ImageViewer *viewer) const;
    void addViewer(ImageViewer *viewer);
    void insertViewer(int index, ImageViewer *viewer);
    void removeViewer(ImageViewer *viewer);

    bool canSwipe() const;
    bool swipeEnabled() const { return m_swipeEnabled; }
    void setSwipeEnabled(bool enabled);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    class Pane;
    bool m_swipeEnabled = false;
};
