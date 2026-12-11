// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the password manager
//
// Translated to C++/Qt 6 from PeaZip's unitpm.pas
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

#include "pea/PasswordList.h"

#include <QDialog>

#include <optional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace ceazip::app {

// PeaZip's password manager: a list of passwords with what each is for,
// kept encrypted with a master password and/or keyfile in PeaZip's own
// file format. Opened (or started) with the master password, edited, and
// written on OK.
class PasswordManagerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PasswordManagerDialog(const QString &listPath, QWidget *parent = nullptr);

    // The list as read or last written; nullopt until opened, and for a
    // damaged list until written anew.
    std::optional<QList<pea::PasswordEntry>> entries() const { return m_entries; }

    // Writes the list when it was opened; stays open, saying why, when it
    // cannot.
    void accept() override;

private:
    void unlock();
    // Shows the fields for a new list or an existing one.
    void showMode();
    void addRow(const pea::PasswordEntry &entry);
    QList<pea::PasswordEntry> shownEntries() const;
    // The master secret from the fields; empty, saying why, when unusable.
    QString masterKey(bool confirmed, QString *keyfile = nullptr);

    QString m_path;
    bool m_exists = false;
    std::optional<QList<pea::PasswordEntry>> m_entries;
    bool m_opened = false;
    bool m_damaged = false; // Opened, but its tag did not match.
    QString m_openedKeyfile; // The keyfile it was opened or started with.
    std::optional<QString> m_newKeyfile; // Another one (or none), once OK was pressed with it.
    QLineEdit *m_master = nullptr;
    QLineEdit *m_confirm = nullptr;
    QLabel *m_confirmLabel = nullptr;
    QLineEdit *m_keyfile = nullptr;
    QPushButton *m_unlock = nullptr;
    QPushButton *m_ok = nullptr;
    QLabel *m_status = nullptr;
    QCheckBox *m_show = nullptr;
    QTableWidget *m_table = nullptr;
    QPushButton *m_add = nullptr;
    QPushButton *m_remove = nullptr;
};

} // namespace ceazip::app
