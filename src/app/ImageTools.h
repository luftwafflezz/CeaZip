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

#pragma once

#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>

#include <optional>

namespace ceazip::app {

// checkimgsupported: the formats PeaZip's image tools work on (by
// extension: .bmp .png .tif .tiff .jpg .jpeg .jpe .jif .jfif .jfi).
bool isEditableImage(const QString &path);

// The size an image is shown (and edited) at: its orientation tag applied.
QSize imageSize(const QString &path);

// PeaZip's resize actions: keep the size (to convert only), resize, fit
// inside a box (screen), or fit the largest side to the box's largest.
enum class ResizeMode { Keep, Resize, FitTo, FitToLargest };

struct ResizeOptions
{
    ResizeMode mode = ResizeMode::Keep;
    QSize size{1024, 768}; // Pixels, or percentages with percent.
    bool percent = false;
};

// The size browser_imgtransform gives an image: fitting never enlarges.
QSize resizedSize(QSize image, const ResizeOptions &options);

// Pixels (or percentages of the height and width) cut from each side.
struct Crop
{
    int top = 0;
    int bottom = 0;
    int left = 0;
    int right = 0;
};

// What browser_imgcrop keeps; nothing when the cuts meet or are negative.
std::optional<QRect> cropRect(QSize image, const Crop &crop, bool percent);

// rotate_picture: 90° left or right, 180°, upside down (flip) or left to
// right (mirror).
enum class Turn { Left, Right, Half, Flip, Mirror };
QImage turned(const QImage &image, Turn turn);

// PeaZip's conversion formats ("No": keep the file's).
enum class ImageFormat { Keep, Bmp, Ico, Jpeg, Png, Tiff, Ppm, Xpm };

struct ImageJob
{
    std::optional<Crop> crop;
    bool cropPercent = false;
    ResizeOptions resize;
    std::optional<Turn> turn;
    ImageFormat format = ImageFormat::Keep;
    int jpegQuality = 90; // PeaZip's default.
    // Replace the file (same format only), or write "name - 1.ext"
    // beside it. A converted image is always a new file, never over
    // another.
    bool replace = true;
};

// Crops, resizes and turns the image in path, and writes it: the path
// written, or an empty string with error set (nothing written then).
QString runImageJob(const QString &path, const ImageJob &job, QString *error);

} // namespace ceazip::app
