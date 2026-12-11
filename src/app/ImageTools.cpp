// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: rotating, resizing, cropping and converting images
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (browser_imgtransform, browser_imgcrop, browser_imgrotate) and img_utils.pas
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

#include "app/ImageTools.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>
#include <QTransform>

namespace ceazip::app {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("ceazip::app::ImageTools", text);
}

// The extension and Qt format name for format.
std::pair<QString, QByteArray> formatOf(ImageFormat format)
{
    switch (format) {
    case ImageFormat::Bmp:
        return {QStringLiteral(".bmp"), "bmp"};
    case ImageFormat::Ico:
        return {QStringLiteral(".ico"), "ico"};
    case ImageFormat::Jpeg:
        return {QStringLiteral(".jpg"), "jpeg"};
    case ImageFormat::Png:
        return {QStringLiteral(".png"), "png"};
    case ImageFormat::Tiff:
        return {QStringLiteral(".tif"), "tiff"};
    case ImageFormat::Ppm:
        return {QStringLiteral(".ppm"), "ppm"};
    case ImageFormat::Xpm:
        return {QStringLiteral(".xpm"), "xpm"};
    case ImageFormat::Keep:
        break;
    }
    return {};
}

bool writeTo(QIODevice *device, const QImage &image, const QByteArray &format, int quality, QString *error)
{
    QImageWriter writer(device, format);
    if (format == "jpeg")
        writer.setQuality(quality);
    if (writer.write(image))
        return true;
    *error = writer.errorString();
    return false;
}

} // namespace

bool isEditableImage(const QString &path)
{
    static const QStringList extensions = {QStringLiteral("bmp"), QStringLiteral("png"),  QStringLiteral("tif"),
                                           QStringLiteral("tiff"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                           QStringLiteral("jpe"), QStringLiteral("jif"),  QStringLiteral("jfif"),
                                           QStringLiteral("jfi")};
    const qsizetype dot = path.lastIndexOf(QLatin1Char('.'));
    return dot > 0 && extensions.contains(path.mid(dot + 1).toLower());
}

QSize resizedSize(QSize image, const ResizeOptions &options)
{
    QSize box = options.size;
    if (options.percent)
        box = QSize(std::max(1, int(qint64(image.width()) * box.width() / 100)),
                    std::max(1, int(qint64(image.height()) * box.height() / 100)));
    if (box.width() <= 0 || box.height() <= 0 || image.isEmpty())
        return image;
    switch (options.mode) {
    case ResizeMode::Keep:
        return image;
    case ResizeMode::Resize:
        return box;
    case ResizeMode::FitTo:
        if (image.width() <= box.width() && image.height() <= box.height())
            return image;
        return image.scaled(box, Qt::KeepAspectRatio);
    case ResizeMode::FitToLargest: {
        // The image's largest side to the box's largest side (a portrait
        // photo fits a landscape screen turned).
        const int largest = std::max(box.width(), box.height());
        const int smallest = std::min(box.width(), box.height());
        const QSize turnedBox = image.width() >= image.height() ? QSize(largest, smallest) : QSize(smallest, largest);
        if (image.width() <= turnedBox.width() && image.height() <= turnedBox.height())
            return image;
        return image.scaled(turnedBox, Qt::KeepAspectRatio);
    }
    }
    return image;
}

std::optional<QRect> cropRect(QSize image, const Crop &crop, bool percent)
{
    qint64 top = crop.top, bottom = crop.bottom, left = crop.left, right = crop.right;
    if (top < 0 || bottom < 0 || left < 0 || right < 0)
        return std::nullopt;
    if (percent) {
        top = image.height() * top / 100;
        bottom = image.height() * bottom / 100;
        left = image.width() * left / 100;
        right = image.width() * right / 100;
    }
    // PeaZip lets the cuts meet (an empty image); CeaZip keeps a pixel.
    if (top + bottom >= image.height() || left + right >= image.width())
        return std::nullopt;
    return QRect(int(left), int(top), int(image.width() - left - right), int(image.height() - top - bottom));
}

QImage turned(const QImage &image, Turn turn)
{
    switch (turn) {
    case Turn::Left:
        return image.transformed(QTransform().rotate(-90));
    case Turn::Right:
        return image.transformed(QTransform().rotate(90));
    case Turn::Half:
        return image.transformed(QTransform().rotate(180));
    case Turn::Flip:
        return image.flipped(Qt::Vertical);
    case Turn::Mirror:
        return image.flipped(Qt::Horizontal);
    }
    return image;
}

QString runImageJob(const QString &path, const ImageJob &job, QString *error)
{
    QImageReader reader(path);
    // As shown: a JPEG's orientation tag is applied, since it is not
    // written back.
    reader.setAutoTransform(true);
    const QByteArray sourceFormat = reader.format();
    QImage image = reader.read();
    if (image.isNull()) {
        *error = tr("%1 could not be read: %2").arg(QFileInfo(path).fileName(), reader.errorString());
        return QString();
    }
    if (job.crop) {
        const std::optional<QRect> rect = cropRect(image.size(), *job.crop, job.cropPercent);
        if (!rect) {
            *error = tr("%1 is too small to cut that much from it.").arg(QFileInfo(path).fileName());
            return QString();
        }
        image = image.copy(*rect);
    }
    const QSize size = resizedSize(image.size(), job.resize);
    if (size != image.size())
        image = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (job.turn)
        image = turned(image, *job.turn);

    const auto [newExtension, newFormat] = formatOf(job.format);
    const QByteArray format = newFormat.isEmpty() ? sourceFormat : newFormat;
    if (format.isEmpty() || !QImageWriter::supportedImageFormats().contains(format)) {
        *error = tr("CeaZip cannot write %1 images.").arg(QString::fromLatin1(format.isEmpty() ? "these" : format));
        return QString();
    }
    if (job.replace && newFormat.isEmpty()) {
        // In place, through a new file put over the old one.
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            *error = file.errorString();
            return QString();
        }
        if (!writeTo(&file, image, format, job.jpegQuality, error))
            return QString();
        if (!file.commit()) {
            *error = file.errorString();
            return QString();
        }
        return path;
    }
    // Beside it: "name.ext", or "name - 1.ext"... when taken; made with
    // O_EXCL, so nothing is ever written over.
    // A dot that starts the name is not an extension.
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    const qsizetype dot = path.lastIndexOf(QLatin1Char('.'));
    const qsizetype split = dot > slash + 1 ? dot : path.size();
    const QString base = path.left(split);
    const QString extension = path.mid(split);
    const QString ext = newExtension.isEmpty() ? extension : newExtension;
    for (int n = 0; n <= 10000; ++n) {
        const QString target = n == 0 ? base + ext : base + QStringLiteral(" - %1").arg(n) + ext;
        if (target == path)
            continue;
        QFile file(target);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            if (QFileInfo::exists(target) || QFileInfo(target).isSymLink())
                continue;
            *error = file.errorString();
            return QString();
        }
        if (!writeTo(&file, image, format, job.jpegQuality, error) || !file.flush()) {
            file.remove();
            return QString();
        }
        return target;
    }
    *error = tr("No free name for the new image beside %1.").arg(QFileInfo(path).fileName());
    return QString();
}

} // namespace ceazip::app
