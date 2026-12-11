// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the image resize and convert dialog
//
// Translated to C++/Qt 6 from PeaZip's unitimgres.pas and peach.pas (do_resize)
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

#include "app/ImageTools.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QSpinBox;

namespace ceazip::app {

// PeaZip's resize and convert dialog: keep the size, resize (pixels or
// percent, keeping the aspect ratio of the first image if wanted), fit
// inside a box or fit the largest side; and the format to write.
class ImageResizeDialog : public QDialog
{
    Q_OBJECT

public:
    // original: the first selected image's size, for the aspect ratio.
    // last: the choices shown first.
    ImageResizeDialog(QSize original, const ImageJob &last, QWidget *parent = nullptr);

    // The resize and format chosen (no crop or turn).
    ImageJob job() const;

private:
    void actionChanged();
    void percentChanged();
    void widthChanged(int width);
    void heightChanged(int height);

    QSize m_original;
    QComboBox *m_action = nullptr;
    QSpinBox *m_width = nullptr;
    QSpinBox *m_height = nullptr;
    QCheckBox *m_percent = nullptr;
    QCheckBox *m_aspect = nullptr;
    QComboBox *m_format = nullptr;
    QSpinBox *m_quality = nullptr;
    bool m_linking = false;
};

} // namespace ceazip::app
