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

#include "core/Trash.h"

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
#include <QScrollBar>
#include <QPaintEvent>
#include <QPainter>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace ceazip::app {

namespace {

// The image at the zoom, drawing only the part that shows: zoomed far in,
// a copy at that size would take gigabytes. Zoomed out, a smaller copy is
// kept, drawn smoothly once.
class Canvas : public QWidget
{
public:
    using QWidget::QWidget;

    void show(const QImage *image, double zoom)
    {
        m_image = image;
        const QSize size(std::max(1, int(image->width() * zoom / 100 + 0.5)),
                         std::max(1, int(image->height() * zoom / 100 + 0.5)));
        m_small = zoom < 100 ? image->scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : QImage();
        setFixedSize(size);
        update();
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (!m_image || m_image->isNull())
            return;
        QPainter painter(this);
        const QRect exposed = event->rect();
        if (!m_small.isNull()) {
            painter.drawImage(exposed.topLeft(), m_small, exposed);
            return;
        }
        const double sx = double(m_image->width()) / width();
        const double sy = double(m_image->height()) / height();
        const QRectF source(exposed.x() * sx, exposed.y() * sy, exposed.width() * sx, exposed.height() * sy);
        painter.drawImage(QRectF(exposed), *m_image, source);
    }

private:
    const QImage *m_image = nullptr;
    QImage m_small;
};

} // namespace

ImageViewer::ImageViewer(const QStringList &images, int current, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_images(images)
{
    setAttribute(Qt::WA_DeleteOnClose, false);
    m_picture = new Canvas(this);
    m_picture->setObjectName(QStringLiteral("picture"));
    m_message = new QLabel(this);
    m_message->setTextFormat(Qt::PlainText); // It may show names.
    m_message->setObjectName(QStringLiteral("message"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->hide();
    m_scroll = new QScrollArea(this);
    m_scroll->setWidget(m_picture);
    m_scroll->setWidgetResizable(false);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setFocusPolicy(Qt::NoFocus);
    // Fitted again whenever the room for the image changes.
    m_scroll->viewport()->installEventFilter(this);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_scroll);
    layout->addWidget(m_message);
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
        // Photos over Qt's usual 256 MB (some 64 megapixels) still open.
        reader.setAllocationLimit(2048);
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
        m_scroll->hide();
        m_message->setText(m_error);
        m_message->show();
    } else {
        m_message->hide();
        m_scroll->show();
        static_cast<Canvas *>(m_picture)->show(&m_image, m_zoom);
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
    // A fitted image is fitted again (the viewport's resize does it); a
    // zoom the user chose stays.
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
    if (!core::moveToTrash(path)) {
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
    if (!wheel(event))
        QWidget::wheelEvent(event);
}

bool ImageViewer::wheel(QWheelEvent *event)
{
    // Ctrl and the wheel zoom; the wheel alone scrolls an image larger than
    // the window, or else moves between images. A notch (120) a step, for
    // touchpads that send it in pieces.
    const int delta = event->angleDelta().y();
    if (delta == 0)
        return false;
    const bool zoom = event->modifiers() & Qt::ControlModifier;
    const bool scrolls = m_scroll->isVisible()
                         && (m_scroll->verticalScrollBar()->maximum() > 0 || m_scroll->horizontalScrollBar()->maximum() > 0);
    if (!zoom && scrolls) {
        m_wheel = 0;
        return false;
    }
    m_wheel += delta;
    while (std::abs(m_wheel) >= 120) {
        const bool up = m_wheel > 0;
        m_wheel -= up ? 120 : -120;
        if (zoom)
            setZoom(up ? zoomedIn(m_zoom) : zoomedOut(m_zoom));
        else
            move(up ? Step::Previous : Step::Next);
    }
    event->accept();
    return true;
}

void ImageViewer::mouseDoubleClickEvent(QMouseEvent *)
{
    toggleFullScreen();
}

bool ImageViewer::eventFilter(QObject *watched, QEvent *event)
{
    // Before the scroll area, which takes Ctrl and the wheel as paging.
    if (watched == m_scroll->viewport() && event->type() == QEvent::Wheel)
        return wheel(static_cast<QWheelEvent *>(event));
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
