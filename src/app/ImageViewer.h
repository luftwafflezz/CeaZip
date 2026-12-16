// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the image viewer
//
// Translated to C++/Qt 6 from PeaZip's unitimgviewer.pas
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#pragma once

#include "app/ViewerZoom.h"

#include <QImage>
#include <QStringList>
#include <QWidget>

#include <optional>

class QLabel;
class QMenu;
class QScrollArea;

namespace ceazip::app {

// PeaZip's image viewer: one image of a folder's images at a time, moved
// through with the arrow keys, Home and End; zoomed by steps, to 100% to
// 500%, or fitted; full screen with Enter; sent to the trash with Delete.
class ImageViewer : public QWidget
{
    Q_OBJECT

public:
    // images: paths, in the order to show them; current: the first shown.
    ImageViewer(const QStringList &images, int current, QWidget *parent = nullptr);

    QString currentImage() const;
    double zoom() const { return m_zoom; }

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void showImage(int index);
    void move(Step step);
    void setZoom(double zoom);
    void fit(Fit how);
    void render();
    bool wheel(QWheelEvent *event);
    void updateTitle();
    void toggleFullScreen();
    void trashCurrent();
    void buildMenu();

    QStringList m_images;
    int m_current = -1;
    QImage m_image;
    QString m_error;
    double m_zoom = 100;
    // Fitted (and fitted again when the window changes size), or not.
    std::optional<Fit> m_fit;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_picture = nullptr;
    QLabel *m_message = nullptr;
    // Wheel turns not yet a whole notch.
    int m_wheel = 0;
    QMenu *m_menu = nullptr;
};

} // namespace ceazip::app
