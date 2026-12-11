// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the password and keyfile prompt
//
// Translated to C++/Qt 6 from PeaZip's unitpw.pas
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

#include "core/Secret.h"
#include "pea/PasswordList.h"

#include <QDialog>

#include <optional>

class QLabel;
class QLineEdit;
class QToolButton;

namespace ceazip::app {

// Asks for what opens an encrypted archive: a password, a keyfile, or both.
class PasswordDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PasswordDialog(const QString &prompt, QWidget *parent = nullptr);

    // Filled in with what was tried before.
    void setSecret(const core::Secret &secret);
    // The password manager's list, offered by description (passwords are
    // not shown); choosing one fills in the password.
    void setSavedPasswords(const QList<pea::PasswordEntry> &entries);
    // nullopt when the keyfile cannot be read.
    std::optional<core::Secret> secret() const;

    // Stays open, saying so, when the keyfile cannot be read.
    void accept() override;

private:
    QLineEdit *m_password = nullptr;
    QLineEdit *m_keyfile = nullptr;
    QLabel *m_problem = nullptr;
    QToolButton *m_saved = nullptr;
};

} // namespace ceazip::app
