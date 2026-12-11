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

#include "app/ImageCropDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

namespace ceazip::app {

ImageCropDialog::ImageCropDialog(const Crop &last, bool percent, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Crop images"));
    const auto box = [this](const char *name, int value) {
        auto *spin = new QSpinBox(this);
        spin->setObjectName(QLatin1String(name));
        spin->setRange(0, 65535);
        spin->setValue(value);
        return spin;
    };
    m_top = box("top", last.top);
    m_bottom = box("bottom", last.bottom);
    m_left = box("left", last.left);
    m_right = box("right", last.right);
    m_percent = new QCheckBox(tr("Percent"), this);
    m_percent->setObjectName(QStringLiteral("percent"));
    m_percent->setChecked(percent);
    connect(m_percent, &QCheckBox::toggled, this, &ImageCropDialog::percentChanged);
    percentChanged();

    auto *form = new QFormLayout;
    form->addRow(tr("Cut from the top:"), m_top);
    form->addRow(tr("Cut from the bottom:"), m_bottom);
    form->addRow(tr("Cut from the left:"), m_left);
    form->addRow(tr("Cut from the right:"), m_right);
    form->addRow(QString(), m_percent);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ImageCropDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ImageCropDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

void ImageCropDialog::percentChanged()
{
    const QString suffix = m_percent->isChecked() ? QStringLiteral("%") : tr(" px");
    for (QSpinBox *spin : {m_top, m_bottom, m_left, m_right}) {
        spin->setMaximum(m_percent->isChecked() ? 99 : 65535);
        spin->setSuffix(suffix);
    }
}

Crop ImageCropDialog::crop() const
{
    return Crop{m_top->value(), m_bottom->value(), m_left->value(), m_right->value()};
}

bool ImageCropDialog::percent() const
{
    return m_percent->isChecked();
}

} // namespace ceazip::app
