// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the image crop dialog
//
// Translated to C++/Qt 6 from PeaZip's unitimgcrop.pas and peach.pas (prepareFormCrop)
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
class QSpinBox;

namespace ceazip::app {

// PeaZip's crop dialog: what to cut from the top, bottom, left and right,
// in pixels or percent.
class ImageCropDialog : public QDialog
{
    Q_OBJECT

public:
    ImageCropDialog(const Crop &last, bool percent, QWidget *parent = nullptr);

    Crop crop() const;
    bool percent() const;

private:
    void percentChanged();

    QSpinBox *m_top = nullptr;
    QSpinBox *m_bottom = nullptr;
    QSpinBox *m_left = nullptr;
    QSpinBox *m_right = nullptr;
    QCheckBox *m_percent = nullptr;
};

} // namespace ceazip::app
