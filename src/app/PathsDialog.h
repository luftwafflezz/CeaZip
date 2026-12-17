// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the paths of the selected items, to copy
//
// Translated to C++/Qt 6 from PeaZip's unitpaths.pas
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

#include <QDialog>
#include <QStringList>

class QPlainTextEdit;

namespace ceazip::app {

// FormPaths: the lines in a text box (to copy part of), and a button that
// copies them all.
class PathsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PathsDialog(const QStringList &lines, QWidget *parent = nullptr);

private:
    QStringList m_lines;
    QPlainTextEdit *m_text = nullptr;
};

} // namespace ceazip::app
