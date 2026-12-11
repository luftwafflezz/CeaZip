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

#include "app/PasswordDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace ceazip::app {

PasswordDialog::PasswordDialog(const QString &prompt, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Password"));

    auto *label = new QLabel(prompt, this);
    label->setObjectName(QStringLiteral("prompt"));
    label->setWordWrap(true);

    m_password = new QLineEdit(this);
    m_password->setObjectName(QStringLiteral("password"));
    m_password->setEchoMode(QLineEdit::Password);
    auto *show = new QCheckBox(tr("Show password"), this);
    show->setObjectName(QStringLiteral("showPassword"));
    connect(show, &QCheckBox::toggled, this, [this](bool on) {
        m_password->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });

    m_keyfile = new QLineEdit(this);
    m_keyfile->setObjectName(QStringLiteral("keyfile"));
    m_keyfile->setPlaceholderText(tr("None"));
    auto *browse = new QPushButton(tr("Browse..."), this);
    connect(browse, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(this, tr("Keyfile"), m_keyfile->text());
        if (!file.isEmpty())
            m_keyfile->setText(file);
    });
    auto *keyfileRow = new QHBoxLayout;
    keyfileRow->addWidget(m_keyfile, 1);
    keyfileRow->addWidget(browse);

    m_problem = new QLabel(this);
    m_problem->setObjectName(QStringLiteral("problem"));
    m_problem->setWordWrap(true);

    auto *form = new QFormLayout;
    form->addRow(tr("Password"), m_password);
    form->addRow(QString(), show);
    form->addRow(tr("Keyfile"), keyfileRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &PasswordDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &PasswordDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    m_password->setFocus();
}

void PasswordDialog::setSecret(const core::Secret &secret)
{
    m_password->setText(secret.password);
    m_keyfile->setText(secret.keyfile);
    m_password->selectAll();
}

std::optional<core::Secret> PasswordDialog::secret() const
{
    return core::makeSecret(m_password->text(), m_keyfile->text());
}

void PasswordDialog::accept()
{
    if (!secret()) {
        m_problem->setText(tr("The keyfile %1 cannot be read.").arg(m_keyfile->text()));
        return;
    }
    QDialog::accept();
}

} // namespace ceazip::app
