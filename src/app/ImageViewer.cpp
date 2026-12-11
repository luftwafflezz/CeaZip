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

#include "app/ImageViewer.h"

#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QFileInfo>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace ceazip::app {

ImageViewer::ImageViewer(const QStringList &images, int current, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_images(images)
{
    setAttribute(Qt::WA_DeleteOnClose, false);
    m_picture = new QLabel(this);
    m_picture->setObjectName(QStringLiteral("picture"));
    m_picture->setAlignment(Qt::AlignCenter);
    m_scroll = new QScrollArea(this);
    m_scroll->setWidget(m_picture);
    m_scroll->setWidgetResizable(true);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    // Fitted again whenever the room for the image changes.
    m_scroll->viewport()->installEventFilter(this);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_scroll);
    setFocusPolicy(Qt::StrongFocus);
    resize(900, 700);
    buildMenu();
    showImage(current);
}

QString ImageViewer::currentImage() const
{
    return m_current >= 0 && m_current < m_images.size() ? m_images.at(m_current) : QString();
}

void ImageViewer::buildMenu()
{
    m_menu = new QMenu(this);
    m_menu->addAction(tr("Next"), this, [this]() { move(Step::Next); });
    m_menu->addAction(tr("Previous"), this, [this]() { move(Step::Previous); });
    m_menu->addAction(tr("First"), this, [this]() { move(Step::First); });
    m_menu->addAction(tr("Last"), this, [this]() { move(Step::Last); });
    m_menu->addSeparator();
    QMenu *zoomMenu = m_menu->addMenu(tr("Zoom"));
    zoomMenu->addAction(tr("Fit"), this, [this]() { fit(Fit::Whole); });
    zoomMenu->addAction(tr("Fit width"), this, [this]() { fit(Fit::Width); });
    zoomMenu->addAction(tr("Fit height"), this, [this]() { fit(Fit::Height); });
    zoomMenu->addSeparator();
    for (int percent : {20, 25, 33, 50, 100, 200, 300, 400, 500})
        zoomMenu->addAction(QStringLiteral("%1%").arg(percent), this, [this, percent]() { setZoom(percent); });
    m_menu->addAction(tr("Zoom in"), this, [this]() { setZoom(zoomedIn(m_zoom)); });
    m_menu->addAction(tr("Zoom out"), this, [this]() { setZoom(zoomedOut(m_zoom)); });
    m_menu->addSeparator();
    m_menu->addAction(tr("Move to the trash..."), this, &ImageViewer::trashCurrent);
    m_menu->addAction(tr("Reload"), this, [this]() { showImage(m_current); });
    m_menu->addAction(tr("Open the folder"), this, [this]() {
        if (!currentImage().isEmpty())
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(currentImage()).absolutePath()));
    });
    m_menu->addSeparator();
    m_menu->addAction(tr("Full screen"), this, &ImageViewer::toggleFullScreen);
}

void ImageViewer::showImage(int index)
{
    m_current = neighbour(int(m_images.size()), index, Step::Stay);
    m_image = QImage();
    m_error.clear();
    if (m_current >= 0) {
        QImageReader reader(m_images.at(m_current));
        reader.setAutoTransform(true);
        m_image = reader.read();
        if (m_image.isNull())
            m_error = tr("%1 cannot be shown: %2").arg(QFileInfo(m_images.at(m_current)).fileName(), reader.errorString());
    } else {
        m_error = tr("No images to show.");
    }
    // applyzoom('open'): fitted when larger, else 100%.
    fit(Fit::Open);
}

void ImageViewer::move(Step step)
{
    const int target = neighbour(int(m_images.size()), m_current, step);
    if (target != m_current)
        showImage(target);
}

void ImageViewer::setZoom(double zoom)
{
    m_fit.reset();
    m_zoom = zoom;
    render();
}

void ImageViewer::fit(Fit how)
{
    m_fit = how;
    m_zoom = fitZoom(m_image.size(), m_scroll->viewport()->size(), how);
    render();
}

void ImageViewer::render()
{
    if (m_image.isNull()) {
        m_picture->setPixmap(QPixmap());
        m_picture->setText(m_error);
    } else {
        m_picture->setText(QString());
        const QSize size(std::max(1, int(m_image.width() * m_zoom / 100 + 0.5)),
                         std::max(1, int(m_image.height() * m_zoom / 100 + 0.5)));
        m_picture->setPixmap(QPixmap::fromImage(
            m_image.scaled(size, Qt::IgnoreAspectRatio, m_zoom < 100 ? Qt::SmoothTransformation : Qt::FastTransformation)));
    }
    updateTitle();
}

void ImageViewer::updateTitle()
{
    const QString path = currentImage();
    if (path.isEmpty()) {
        setWindowTitle(tr("Image viewer"));
        return;
    }
    const QFileInfo info(path);
    QStringList parts{info.fileName()};
    if (!m_image.isNull())
        parts << QStringLiteral("%1 × %2").arg(m_image.width()).arg(m_image.height());
    parts << QLocale().formattedDataSize(info.size()) << QStringLiteral("%1%").arg(qRound(m_zoom))
          << QStringLiteral("%1/%2").arg(m_current + 1).arg(m_images.size());
    setWindowTitle(parts.join(QStringLiteral(" — ")));
}

void ImageViewer::toggleFullScreen()
{
    // setimmersiveviewer: and fitted again, as the room changed.
    setWindowState(windowState() ^ Qt::WindowFullScreen);
    fit(Fit::Open);
}

void ImageViewer::trashCurrent()
{
    const QString path = currentImage();
    if (path.isEmpty())
        return;
    if (QMessageBox::question(this, tr("Move to the trash"),
                              tr("Move %1 to the trash?").arg(QFileInfo(path).fileName()))
        != QMessageBox::Yes)
        return;
    if (!QFile::moveToTrash(path)) {
        QMessageBox::warning(this, tr("Move to the trash"),
                             tr("%1 could not be moved to the trash.").arg(QFileInfo(path).fileName()));
        return;
    }
    // open_next_item: the image that followed, or the new last.
    m_images.removeAt(m_current);
    showImage(m_current);
}

void ImageViewer::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Right:
    case Qt::Key_PageDown:
    case Qt::Key_Space:
        move(Step::Next);
        return;
    case Qt::Key_Left:
    case Qt::Key_PageUp:
    case Qt::Key_Backspace:
        move(Step::Previous);
        return;
    case Qt::Key_Home:
        move(Step::First);
        return;
    case Qt::Key_End:
        move(Step::Last);
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        setZoom(zoomedIn(m_zoom));
        return;
    case Qt::Key_Minus:
        setZoom(zoomedOut(m_zoom));
        return;
    case Qt::Key_0:
        fit(Fit::Whole);
        return;
    case Qt::Key_1:
    case Qt::Key_2:
    case Qt::Key_3:
    case Qt::Key_4:
    case Qt::Key_5:
        // PeaZip's 1 to 5: 100% to 500%.
        setZoom(100 * (event->key() - Qt::Key_0));
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_F11:
        toggleFullScreen();
        return;
    case Qt::Key_Escape:
        if (windowState() & Qt::WindowFullScreen)
            toggleFullScreen();
        else
            close();
        return;
    case Qt::Key_Delete:
        trashCurrent();
        return;
    case Qt::Key_F5:
        showImage(m_current);
        return;
    default:
        QWidget::keyPressEvent(event);
    }
}

void ImageViewer::wheelEvent(QWheelEvent *event)
{
    // Ctrl and the wheel zoom; the wheel alone scrolls, or moves between
    // images when the whole image is shown.
    const int delta = event->angleDelta().y();
    if (delta == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    if (event->modifiers() & Qt::ControlModifier)
        setZoom(delta > 0 ? zoomedIn(m_zoom) : zoomedOut(m_zoom));
    else
        move(delta > 0 ? Step::Previous : Step::Next);
    event->accept();
}

void ImageViewer::mouseDoubleClickEvent(QMouseEvent *)
{
    toggleFullScreen();
}

bool ImageViewer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_scroll->viewport() && event->type() == QEvent::Resize && m_fit) {
        const double zoom = fitZoom(m_image.size(), m_scroll->viewport()->size(), *m_fit);
        if (zoom != m_zoom) {
            m_zoom = zoom;
            render();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ImageViewer::contextMenuEvent(QContextMenuEvent *event)
{
    m_menu->popup(event->globalPos());
}

} // namespace ceazip::app
