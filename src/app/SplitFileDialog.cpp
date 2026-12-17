// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Split file dialog
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_rfs_cl and the
// "split" type of the add panel) (https://github.com/peazip/PeaZip, revision
// a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-10. Later changes are
// recorded in the Git history.
//
// Changed: written for Qt as a dialog of its own.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at your
// option) any later version. See LICENSE and NOTICE for details.

#include "app/SplitFileDialog.h"

#include "core/backends/SevenZipAddCommand.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QSpinBox>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

constexpr int kCustom = 0;

} // namespace

SplitFileDialog::SplitFileDialog(const QString &file, qint64 fileSize, QWidget *parent)
    : QDialog(parent)
    , m_fileSize(fileSize)
{
    setWindowTitle(tr("Split %1").arg(QFileInfo(file).fileName()));

    m_size = new QComboBox(this);
    m_size->setObjectName(QStringLiteral("volumeSize"));
    m_size->addItem(tr("Custom"), qint64(0));
    const QList<core::VolumePreset> presets = core::volumePresets();
    for (const core::VolumePreset &preset : presets)
        m_size->addItem(preset.name, preset.bytes);
    m_size->setCurrentIndex(presets.isEmpty() ? kCustom : 1);

    m_custom = new QSpinBox(this);
    m_custom->setObjectName(QStringLiteral("customSize"));
    m_custom->setRange(1, 1 << 30);
    m_custom->setValue(100);
    m_unit = new QComboBox(this);
    m_unit->setObjectName(QStringLiteral("customUnit"));
    m_unit->addItem(QStringLiteral("B"), qint64(1));
    m_unit->addItem(QStringLiteral("KB"), qint64(1024));
    m_unit->addItem(QStringLiteral("MB"), qint64(1024) * 1024);
    m_unit->addItem(QStringLiteral("GB"), qint64(1024) * 1024 * 1024);
    m_unit->setCurrentIndex(2);
    auto *customRow = new QHBoxLayout;
    customRow->addWidget(m_custom, 1);
    customRow->addWidget(m_unit);

    // PeaZip's ComboBoxSplitAlgo; its default is no check.
    m_check = new QComboBox(this);
    m_check->setObjectName(QStringLiteral("check"));
    m_check->addItem(tr("None"), QStringLiteral("NOALGO"));
    for (const char *name : {"CRC32", "CRC64", "ADLER32", "MD5", "SHA1", "RIPEMD160", "SHA256", "SHA512",
                             "SHA3_256", "SHA3_512", "BLAKE2S", "BLAKE2B", "WHIRLPOOL"})
        m_check->addItem(QString::fromLatin1(name), QString::fromLatin1(name));

    m_count = new QLabel(this);
    m_count->setTextFormat(Qt::PlainText); // It may show names.
    m_count->setObjectName(QStringLiteral("volumeCount"));

    auto *form = new QFormLayout;
    form->addRow(tr("Volume size:"), m_size);
    form->addRow(QString(), customRow);
    form->addRow(tr("Check each volume:"), m_check);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_count);
    layout->addWidget(buttons);

    connect(m_size, &QComboBox::currentIndexChanged, this, &SplitFileDialog::update);
    connect(m_custom, &QSpinBox::valueChanged, this, &SplitFileDialog::update);
    connect(m_unit, &QComboBox::currentIndexChanged, this, &SplitFileDialog::update);
    update();
}

qint64 SplitFileDialog::volumeSize() const
{
    if (m_size->currentIndex() == kCustom)
        return m_custom->value() * m_unit->currentData().toLongLong();
    return m_size->currentData().toLongLong();
}

void SplitFileDialog::setVolumeSize(qint64 bytes)
{
    m_size->setCurrentIndex(kCustom);
    m_unit->setCurrentIndex(0);
    m_custom->setValue(int(std::min<qint64>(bytes, m_custom->maximum())));
}

qint64 SplitFileDialog::volumeCount() const
{
    const qint64 size = volumeSize();
    return size > 0 ? std::max<qint64>(1, (m_fileSize + size - 1) / size) : 1;
}

void SplitFileDialog::accept()
{
    const qint64 count = volumeCount();
    if (count > 9999
        && QMessageBox::question(this, windowTitle(),
                                 tr("This makes %1 volumes. It seems a lot! Continue anyway?").arg(count))
               != QMessageBox::Yes)
        return;
    QDialog::accept();
}

QString SplitFileDialog::check() const
{
    return m_check->currentData().toString();
}

void SplitFileDialog::update()
{
    const bool custom = m_size->currentIndex() == kCustom;
    m_custom->setEnabled(custom);
    m_unit->setEnabled(custom);
    const qint64 count = volumeCount();
    m_count->setText(tr("%n volume(s)", nullptr, int(std::min<qint64>(count, 1 << 30))));
}

} // namespace ceazip::app
