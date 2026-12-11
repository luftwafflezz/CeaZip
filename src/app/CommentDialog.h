// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the archive comment dialog
//
// Translated to C++/Qt 6 from PeaZip's unitcomment.pas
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
class QPlainTextEdit;

namespace ceazip::app {

// Shows an archive's comment for editing; it can be loaded from a text
// file, saved to one, or reset to what it was.
class CommentDialog : public QDialog
{
    Q_OBJECT

public:
    CommentDialog(const QString &archiveName, const QString &comment, QWidget *parent = nullptr);

    QString comment() const;
    // Whether the text differs from the comment shown at first (line ends
    // aside).
    bool changed() const;
    // For comments CeaZip cannot write, saying why.
    void setReadOnly(const QString &why);

    void reset();
    // Replace the text with a file's, or write it to one; false when the
    // file cannot be read or written.
    bool load(const QString &path);
    bool save(const QString &path) const;

private:
    QString m_original;
    QString m_shown; // comment() as the editor first showed m_original.
    QPlainTextEdit *m_edit = nullptr;
    QLabel *m_note = nullptr;
    QWidget *m_editButtons = nullptr;
};

} // namespace ceazip::app
