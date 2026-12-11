// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Secure delete dialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// After PeaZip's delete confirmation and erase modes (peach.pas
// erase_fromname, by Giorgio Tani, https://github.com/peazip/PeaZip,
// revision a0fcc32; LGPL-3.0-or-later).
// Changed: written for Qt as a dialog of its own, listing what goes.

#pragma once

#include <QDialog>
#include <QStringList>

class QComboBox;

namespace ceazip::app {

// Confirms deleting paths and asks how: to the trash, deleted, or
// overwritten first. Cancel is the default.
class SecureDeleteDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SecureDeleteDialog(const QStringList &paths, QWidget *parent = nullptr);

    QString level() const; // pea's WIPE level: "VERY_FAST"...

private:
    QComboBox *m_level = nullptr;
};

} // namespace ceazip::app
