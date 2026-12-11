// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the advanced filters dialog
//
// Translated to C++/Qt 6 from PeaZip's unitadvf.pas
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

#include "core/backends/SevenZipCommand.h"

#include <QDialog>

class QCheckBox;
class QPlainTextEdit;

namespace ceazip::app {

// PeaZip's advanced filters: wildcards of the names to take ("include
// only", when extracting) and to leave (when adding and extracting), one a
// line, through subfolders or not.
class FiltersDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FiltersDialog(const core::Filters &filters, QWidget *parent = nullptr);

    core::Filters filters() const;

private:
    QCheckBox *m_use = nullptr;
    QPlainTextEdit *m_include = nullptr;
    QCheckBox *m_includeRecursive = nullptr;
    QPlainTextEdit *m_exclude = nullptr;
    QCheckBox *m_excludeRecursive = nullptr;
};

} // namespace ceazip::app
