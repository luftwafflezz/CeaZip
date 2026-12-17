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
#include <QPainter>
#include <QSaveFile>
#include <QTransform>
#include <QtEndian>

#include <algorithm>
#include <limits>
#include <optional>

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

QSize imageSize(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QSize size = reader.size();
    if (reader.transformation() & QImageIOHandler::TransformationRotate90)
        size.transpose();
    return size;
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
        // The image's largest side to the box's largest side, when larger
        // (a portrait photo fits a landscape screen turned); the other
        // side follows.
        const qint64 largestBox = std::max(box.width(), box.height());
        const qint64 largestImage = std::max(image.width(), image.height());
        if (largestImage <= largestBox)
            return image;
        return QSize(std::max<qint64>(1, image.width() * largestBox / largestImage),
                     std::max<qint64>(1, image.height() * largestBox / largestImage));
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
    // flipped() came in Qt 6.9; mirrored() is deprecated from then.
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    case Turn::Flip:
        return image.flipped(Qt::Vertical);
    case Turn::Mirror:
        return image.flipped(Qt::Horizontal);
#else
    case Turn::Flip:
        return image.mirrored(false, true);
    case Turn::Mirror:
        return image.mirrored(true, false);
#endif
    }
    return image;
}

namespace {

// The images an animated PNG says it has (its acTL chunk, before the
// image data): its frames, plus the default image when that is not the
// first frame (no fcTL before the image data). 0 when that count cannot
// be right; 1 for any other file. Qt reads the first image only, and
// counts one.
int pngFrames(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.read(8) != QByteArray("\x89PNG\r\n\x1a\n", 8))
        return 1;
    // Each chunk moves on by at least its 12 bytes, so this ends.
    std::optional<quint32> frames;
    bool outside = false; // The default image is not part of the animation.
    while (true) {
        const QByteArray head = file.read(8);
        if (head.size() != 8)
            break;
        const quint32 length = qFromBigEndian<quint32>(head.constData());
        const QByteArray type = head.mid(4);
        if (type == "IDAT" || type == "IEND") {
            outside = frames.has_value();
            break;
        }
        if (frames && type == "fcTL")
            break; // The default image is the first frame.
        if (!frames && type == "acTL") {
            const QByteArray data = file.read(4);
            if (data.size() != 4)
                return 0;
            frames = qFromBigEndian<quint32>(data.constData());
            if (!file.seek(file.pos() + qint64(length)))
                break;
            continue;
        }
        if (!file.seek(file.pos() + qint64(length) + 4))
            break;
    }
    if (!frames)
        return 1;
    // A frame takes an fcTL chunk (38 bytes) at least: more than the file
    // can hold, or none, is not a count to show.
    if (*frames == 0 || *frames > quint64(file.size()) / 38
        || *frames >= quint32(std::numeric_limits<int>::max()))
        return 0;
    return int(*frames) + (outside ? 1 : 0);
}

} // namespace

QString runImageJob(const QString &path, const ImageJob &job, QString *error)
{
    const QString name = QFileInfo(path).fileName();
    QImageReader reader(path);
    // As shown: a JPEG's orientation tag is applied, since it is not
    // written back.
    reader.setAutoTransform(true);
    const QByteArray sourceFormat = reader.format();
    // Only the first page or frame is read: written over the file, the
    // others would be lost.
    const int pngImages = pngFrames(path);
    const int frames = std::max(reader.imageCount(), pngImages);
    if (job.replace && job.format == ImageFormat::Keep && (frames > 1 || pngImages == 0)) {
        if (frames > 1) {
            *error = tr("%1 has %2 pages or frames, and only the first can be edited: replacing it would lose "
                        "the others. Write new files instead.")
                         .arg(name)
                         .arg(frames);
        } else {
            *error = tr("%1 has several pages or frames, and only the first can be edited: replacing it would "
                        "lose the others. Write new files instead.")
                         .arg(name);
        }
        return QString();
    }
    QImage image = reader.read();
    if (image.isNull()) {
        *error = tr("%1 could not be read: %2").arg(name, reader.errorString());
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
        *error = tr("%1: CeaZip cannot write %2 images.")
                     .arg(name, QString::fromLatin1(format.isEmpty() ? QByteArray("such") : format));
        return QString();
    }
    // JPEG has no transparency: on white, not black.
    if (format == "jpeg" && image.hasAlphaChannel()) {
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        QPainter painter(&flat);
        painter.drawImage(0, 0, image);
        painter.end();
        image = flat;
    }
    const auto failed = [&name, error](const QString &why) {
        *error = tr("%1: %2").arg(name, why);
        return QString();
    };
    if (job.replace && newFormat.isEmpty()) {
        // In place, through a new file put over the old one.
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return failed(file.errorString());
        QString why;
        if (!writeTo(&file, image, format, job.jpegQuality, &why))
            return failed(why);
        if (!file.commit())
            return failed(file.errorString());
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
            return failed(file.errorString());
        }
        QString why;
        if (!writeTo(&file, image, format, job.jpegQuality, &why) || !file.flush()) {
            file.remove();
            return failed(why.isEmpty() ? file.errorString() : why);
        }
        return target;
    }
    return failed(tr("no free name for the new image beside it."));
}

} // namespace ceazip::app
