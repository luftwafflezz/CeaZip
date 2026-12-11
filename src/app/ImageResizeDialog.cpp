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

#include "app/ImageResizeDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QSpinBox>
#include <QVBoxLayout>

namespace ceazip::app {

ImageResizeDialog::ImageResizeDialog(QSize original, const ImageJob &last, QWidget *parent)
    : QDialog(parent)
    , m_original(original.isEmpty() ? QSize(1024, 768) : original)
{
    setWindowTitle(tr("Resize and convert images"));
    m_action = new QComboBox(this);
    m_action->setObjectName(QStringLiteral("action"));
    m_action->addItems({tr("Keep the size"), tr("Resize"), tr("Fit to"), tr("Fit to, largest side")});
    m_action->setToolTip(tr("Fitting only makes larger images smaller; \"largest side\" fits the image's "
                            "largest side to the largest of the two sizes."));
    m_width = new QSpinBox(this);
    m_width->setObjectName(QStringLiteral("width"));
    m_height = new QSpinBox(this);
    m_height->setObjectName(QStringLiteral("height"));
    for (QSpinBox *box : {m_width, m_height})
        box->setRange(1, 65535);
    m_percent = new QCheckBox(tr("Percent"), this);
    m_percent->setObjectName(QStringLiteral("percent"));
    m_aspect = new QCheckBox(tr("Keep the aspect ratio"), this);
    m_aspect->setObjectName(QStringLiteral("aspect"));
    m_aspect->setChecked(true);
    m_format = new QComboBox(this);
    m_format->setObjectName(QStringLiteral("format"));
    // In ImageFormat's order (PeaZip's).
    m_format->addItems({tr("Keep the format"), QStringLiteral("BMP"), QStringLiteral("ICO"), QStringLiteral("JPEG"),
                        QStringLiteral("PNG"), QStringLiteral("TIFF"), QStringLiteral("PPM"), QStringLiteral("XPM")});
    m_quality = new QSpinBox(this);
    m_quality->setObjectName(QStringLiteral("quality"));
    m_quality->setRange(1, 100);
    m_quality->setSuffix(QStringLiteral("%"));
    m_quality->setToolTip(tr("JPEG quality"));

    m_action->setCurrentIndex(int(last.resize.mode));
    m_percent->setChecked(last.resize.percent);
    // prepareFormImgRes: resizing to pixels starts at the image's own size
    // (OK alone changes nothing); percentages and fitting boxes as last.
    const QSize start = last.resize.mode == ResizeMode::Resize && !last.resize.percent ? m_original
                                                                                        : last.resize.size;
    m_linking = true;
    m_width->setValue(start.width());
    m_height->setValue(start.height());
    m_linking = false;
    m_format->setCurrentIndex(int(last.format));
    m_quality->setValue(last.jpegQuality);

    connect(m_action, &QComboBox::currentIndexChanged, this, &ImageResizeDialog::actionChanged);
    connect(m_percent, &QCheckBox::toggled, this, &ImageResizeDialog::percentChanged);
    connect(m_width, &QSpinBox::valueChanged, this, &ImageResizeDialog::widthChanged);
    connect(m_height, &QSpinBox::valueChanged, this, &ImageResizeDialog::heightChanged);
    connect(m_format, &QComboBox::currentIndexChanged, this,
            [this]() { m_quality->setEnabled(m_format->currentIndex() == int(ImageFormat::Jpeg)); });
    actionChanged();
    m_quality->setEnabled(m_format->currentIndex() == int(ImageFormat::Jpeg));

    auto *size = new QHBoxLayout;
    size->addWidget(m_width);
    size->addWidget(m_height);
    auto *options = new QHBoxLayout;
    options->addWidget(m_percent);
    options->addWidget(m_aspect);
    auto *format = new QHBoxLayout;
    format->addWidget(m_format, 1);
    format->addWidget(m_quality);
    auto *form = new QFormLayout;
    form->addRow(tr("Action:"), m_action);
    form->addRow(tr("Width and height:"), size);
    form->addRow(QString(), options);
    form->addRow(tr("Convert to:"), format);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ImageResizeDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ImageResizeDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

void ImageResizeDialog::actionChanged()
{
    const auto mode = ResizeMode(m_action->currentIndex());
    const bool sized = mode != ResizeMode::Keep;
    m_width->setEnabled(sized);
    m_height->setEnabled(sized);
    // setformaspect: fitting keeps the aspect ratio itself, in pixels.
    const bool fitting = mode == ResizeMode::FitTo || mode == ResizeMode::FitToLargest;
    if (fitting) {
        m_percent->setChecked(false);
        m_aspect->setChecked(true);
    }
    m_percent->setEnabled(sized && !fitting);
    m_aspect->setEnabled(sized && !fitting);
}

void ImageResizeDialog::percentChanged()
{
    // As PeaZip: 100% both, or the image's own size.
    m_linking = true;
    if (m_percent->isChecked()) {
        m_width->setValue(100);
        m_height->setValue(100);
    } else {
        m_width->setValue(m_original.width());
        m_height->setValue(m_original.height());
    }
    m_linking = false;
}

void ImageResizeDialog::widthChanged(int width)
{
    if (m_linking || !m_aspect->isChecked() || ResizeMode(m_action->currentIndex()) != ResizeMode::Resize)
        return;
    m_linking = true;
    m_height->setValue(m_percent->isChecked()
                           ? width
                           : std::max(1, int(qint64(width) * m_original.height() / m_original.width())));
    m_linking = false;
}

void ImageResizeDialog::heightChanged(int height)
{
    if (m_linking || !m_aspect->isChecked() || ResizeMode(m_action->currentIndex()) != ResizeMode::Resize)
        return;
    m_linking = true;
    m_width->setValue(m_percent->isChecked()
                          ? height
                          : std::max(1, int(qint64(height) * m_original.width() / m_original.height())));
    m_linking = false;
}

ImageJob ImageResizeDialog::job() const
{
    ImageJob job;
    job.resize.mode = ResizeMode(m_action->currentIndex());
    job.resize.size = QSize(m_width->value(), m_height->value());
    job.resize.percent = m_percent->isChecked();
    job.format = ImageFormat(m_format->currentIndex());
    job.jpegQuality = m_quality->value();
    return job;
}

} // namespace ceazip::app
