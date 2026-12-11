// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the name input dialog
//
// Translated to C++/Qt 6 from PeaZip's unitinput.pas and peach.pas (pInputQuery)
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

class QLabel;
class QLineEdit;

namespace ceazip::app {

// PeaZip's input box (pInputQuery) for a file or folder name: OK checks it
// (core::isValidFileName()) and says why a name is refused. For renaming,
// unitinput's tools: lower and upper case, a timestamp, the folder's name
// before or after, and back to the name as it was.
class InputDialog : public QDialog
{
    Q_OBJECT

public:
    InputDialog(const QString &title, const QString &prompt, const QString &text, QWidget *parent = nullptr);

    // Shows the rename tools, for a name in folderPath (folder: the item
    // is a folder, whose name has no extension).
    void setRenameTools(const QString &folderPath, bool folder);
    QString text() const;

    void accept() override;

private:
    QString m_original;
    QLineEdit *m_edit = nullptr;
    QLabel *m_warning = nullptr;
};

} // namespace ceazip::app
