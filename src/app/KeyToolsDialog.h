// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: keyfiles and random passwords
//
// Translated to C++/Qt 6 from PeaZip's unitkf.pas (FormKF)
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

class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace ceazip::app {

// FormKF: suggests random passwords, creates keyfiles, and gives a file's
// hash to use as a password.
class KeyToolsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit KeyToolsDialog(QWidget *parent = nullptr);

private:
    void suggest();
    void createKeyfile();
    void passwordFromFile();

    QSpinBox *m_length = nullptr;
    QCheckBox *m_lettersAndDigits = nullptr;
    QLineEdit *m_password = nullptr;
    QLineEdit *m_hashPassword = nullptr;
    QLabel *m_keyfileStatus = nullptr;
};

} // namespace ceazip::app
