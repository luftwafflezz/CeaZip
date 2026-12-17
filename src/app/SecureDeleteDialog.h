// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Secure delete dialog
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (the delete confirmation
// and erase_fromname) (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// Changed: written for Qt as a dialog of its own, listing what goes.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at your
// option) any later version. See LICENSE and NOTICE for details.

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
