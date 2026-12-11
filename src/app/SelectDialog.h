// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Select... dialog
//
// Translated to C++/Qt 6 from PeaZip's unitselect.pas and peach.pas (advancedselect)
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

#include "core/Selection.h"

#include <QDialog>

class QComboBox;

namespace ceazip::app {

// PeaZip's Select... dialog: select items like the current one (by type,
// first letter, attributes, date or size), adding to or taking from the
// selection; or select all, or invert the selection.
class SelectDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Choice { By, All, Invert };

    // packedSizes: offer the packed size choices (in archives). byIndex
    // and modeIndex: the choices shown first (the last ones used).
    SelectDialog(bool packedSizes, int byIndex, int modeIndex, QWidget *parent = nullptr);

    Choice choice() const { return m_choice; }
    core::SelectBy by() const;
    core::SizeOf sizeOf() const;
    core::SelectMode mode() const;
    int byIndex() const;
    int modeIndex() const;

private:
    QComboBox *m_by = nullptr;
    QComboBox *m_mode = nullptr;
    Choice m_choice = Choice::By;
};

} // namespace ceazip::app
