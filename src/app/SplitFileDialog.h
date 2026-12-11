// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Split file dialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// After PeaZip's split options (peach.pas compose_rfs_cl and the "split"
// type of the add panel, by Giorgio Tani, https://github.com/peazip/PeaZip,
// revision a0fcc32; LGPL-3.0-or-later).
// Changed: written for Qt as a dialog of its own.

#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QSpinBox;

namespace ceazip::app {

// Asks how to split a file: the volume size and the check of each volume.
class SplitFileDialog : public QDialog
{
    Q_OBJECT

public:
    SplitFileDialog(const QString &file, qint64 fileSize, QWidget *parent = nullptr);

    qint64 volumeSize() const; // Bytes.
    void setVolumeSize(qint64 bytes); // As a custom size.
    QString check() const; // PeaZip's name: "CRC32"..., "NOALGO" for none.
    qint64 volumeCount() const;

    // Asks first when that makes over 9999 volumes, as pea does.
    void accept() override;

private:
    void update();

    qint64 m_fileSize = 0;
    QComboBox *m_size = nullptr;
    QSpinBox *m_custom = nullptr;
    QComboBox *m_unit = nullptr;
    QComboBox *m_check = nullptr;
    QLabel *m_count = nullptr;
};

} // namespace ceazip::app
