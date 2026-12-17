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

#include "app/PasswordManagerDialog.h"

#include "core/Secret.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace ceazip::app {

PasswordManagerDialog::PasswordManagerDialog(const QString &listPath, QWidget *parent)
    : QDialog(parent)
    , m_path(listPath)
    , m_exists(QFileInfo::exists(listPath))
{
    setWindowTitle(tr("Password manager"));

    m_master = new QLineEdit(this);
    m_master->setObjectName(QStringLiteral("masterPassword"));
    m_master->setEchoMode(QLineEdit::Password);
    m_confirm = new QLineEdit(this);
    m_confirm->setObjectName(QStringLiteral("confirmMaster"));
    m_confirm->setEchoMode(QLineEdit::Password);
    m_keyfile = new QLineEdit(this);
    m_keyfile->setObjectName(QStringLiteral("masterKeyfile"));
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
    m_unlock = new QPushButton(this);
    m_unlock->setObjectName(QStringLiteral("unlock"));
    connect(m_unlock, &QPushButton::clicked, this, &PasswordManagerDialog::unlock);

    auto *form = new QFormLayout;
    form->addRow(tr("Master password"), m_master);
    m_confirmLabel = new QLabel(tr("Confirm"), this);
    form->addRow(m_confirmLabel, m_confirm);
    form->addRow(tr("Keyfile"), keyfileRow);
    form->addRow(QString(), m_unlock);
    m_status = new QLabel(this);
    m_status->setTextFormat(Qt::PlainText); // It may show names.
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setWordWrap(true);

    m_table = new QTableWidget(0, 2, this);
    m_table->setObjectName(QStringLiteral("entries"));
    m_table->setHorizontalHeaderLabels({tr("Password"), tr("Description")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEnabled(false);
    m_show = new QCheckBox(tr("Show passwords"), this);
    m_show->setObjectName(QStringLiteral("showPasswords"));
    connect(m_show, &QCheckBox::toggled, this, [this](bool on) {
        for (int row = 0; row < m_table->rowCount(); ++row) {
            if (auto *edit = qobject_cast<QLineEdit *>(m_table->cellWidget(row, 0)))
                edit->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        }
    });
    m_add = new QPushButton(tr("Add"), this);
    m_add->setObjectName(QStringLiteral("add"));
    m_add->setEnabled(false);
    connect(m_add, &QPushButton::clicked, this, [this]() {
        addRow({});
        m_table->setCurrentCell(m_table->rowCount() - 1, 0);
        m_table->cellWidget(m_table->rowCount() - 1, 0)->setFocus();
    });
    m_remove = new QPushButton(tr("Remove"), this);
    m_remove->setObjectName(QStringLiteral("remove"));
    m_remove->setEnabled(false);
    connect(m_remove, &QPushButton::clicked, this, [this]() {
        if (m_table->currentRow() >= 0)
            m_table->removeRow(m_table->currentRow());
    });
    auto *rowButtons = new QHBoxLayout;
    rowButtons->addWidget(m_add);
    rowButtons->addWidget(m_remove);
    rowButtons->addStretch(1);
    rowButtons->addWidget(m_show);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &PasswordManagerDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &PasswordManagerDialog::reject);
    // Enter in the master fields opens the list, not OK.
    for (QPushButton *button : buttons->findChildren<QPushButton *>())
        button->setAutoDefault(false);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_unlock->setDefault(true);
    showMode();

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_status);
    layout->addWidget(m_table, 1);
    layout->addLayout(rowButtons);
    layout->addWidget(buttons);
    resize(520, 420);
}

void PasswordManagerDialog::showMode()
{
    m_unlock->setText(m_exists ? tr("Open") : tr("Create"));
    // Asked only for a new list, until it is open.
    m_confirm->setVisible(!m_exists);
    m_confirmLabel->setVisible(!m_exists);
    m_status->setText(m_exists ? tr("Enter the master password and/or keyfile of the list.")
                               : tr("No list yet: choose a master password and/or keyfile for a new one."));
}

QString PasswordManagerDialog::masterKey(bool confirmed, QString *keyfile)
{
    const std::optional<core::Secret> secret = core::makeSecret(m_master->text(), m_keyfile->text());
    if (!secret) {
        m_status->setText(tr("The keyfile %1 cannot be read.").arg(m_keyfile->text()));
        return QString();
    }
    // Since PeaZip 11.3 the list needs a master password or keyfile.
    if (secret->isEmpty()) {
        m_status->setText(tr("Enter a master password, a keyfile, or both."));
        return QString();
    }
    if (confirmed && m_confirm->text() != m_master->text()) {
        m_status->setText(tr("The master passwords do not match."));
        return QString();
    }
    if (keyfile)
        *keyfile = secret->keyfile;
    return secret->combined();
}

void PasswordManagerDialog::unlock()
{
    // A list copied in, or removed, since the dialog opened.
    if (QFileInfo::exists(m_path) != m_exists) {
        m_exists = !m_exists;
        showMode();
        m_status->setText(m_exists ? tr("A list appeared at %1 meanwhile: enter its master password and/or "
                                        "keyfile, and Open.")
                                         .arg(m_path)
                                   : tr("The list at %1 is gone: a new one can be started.").arg(m_path));
        return;
    }
    QString keyfile;
    const QString key = masterKey(!m_exists, &keyfile);
    if (key.isEmpty())
        return;
    QList<pea::PasswordEntry> entries;
    if (m_exists) {
        const pea::PasswordListResult read = pea::readPasswordList(m_path, key);
        switch (read.status) {
        case pea::PasswordListStatus::Ok:
            m_status->setText(tr("%n password(s).", nullptr, int(read.entries.size())));
            break;
        case pea::PasswordListStatus::Damaged:
            m_status->setText(tr("The list is damaged (changed or cut off): what could be read is shown. "
                                 "OK writes it anew, keeping the damaged one as %1.")
                                  .arg(QFileInfo(m_path).fileName() + QStringLiteral(".damaged")));
            m_damaged = true;
            break;
        case pea::PasswordListStatus::WrongPassword:
            m_status->setText(tr("Wrong master password or keyfile."));
            return;
        case pea::PasswordListStatus::NotAList:
            m_status->setText(tr("%1 is not a password list; it is left as it is.").arg(m_path));
            return;
        case pea::PasswordListStatus::Missing:
        case pea::PasswordListStatus::Unreadable:
            m_status->setText(tr("%1 cannot be read.").arg(m_path));
            return;
        }
        entries = read.entries;
    } else {
        m_status->setText(tr("A new, empty list: it is written on OK."));
    }
    m_opened = true;
    m_openedKeyfile = keyfile;
    if (!m_damaged)
        m_entries = entries;
    m_table->setRowCount(0);
    for (const pea::PasswordEntry &entry : std::as_const(entries))
        addRow(entry);
    m_table->setEnabled(true);
    m_add->setEnabled(true);
    m_remove->setEnabled(true);
    m_unlock->setEnabled(false);
    // From now on the master fields are what the list is written with.
    m_confirm->setText(m_master->text());
    m_confirm->setVisible(true);
    m_confirmLabel->setVisible(true);
    m_unlock->setDefault(false);
    m_ok->setDefault(true);
}

void PasswordManagerDialog::addRow(const pea::PasswordEntry &entry)
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    auto *password = new QLineEdit(entry.password, m_table);
    password->setEchoMode(m_show->isChecked() ? QLineEdit::Normal : QLineEdit::Password);
    password->setFrame(false);
    m_table->setCellWidget(row, 0, password);
    m_table->setItem(row, 1, new QTableWidgetItem(entry.description));
}

QList<pea::PasswordEntry> PasswordManagerDialog::shownEntries() const
{
    QList<pea::PasswordEntry> entries;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const auto *password = qobject_cast<QLineEdit *>(m_table->cellWidget(row, 0));
        const QTableWidgetItem *description = m_table->item(row, 1);
        if (password && !password->text().isEmpty())
            entries.append({password->text(), description ? description->text() : QString()});
    }
    return entries;
}

void PasswordManagerDialog::accept()
{
    if (!m_opened) {
        QDialog::accept(); // Never opened: nothing to write.
        return;
    }
    QString keyfile;
    const QString key = masterKey(true, &keyfile);
    if (key.isEmpty())
        return;
    // The password is confirmed in its field; another keyfile with a
    // second OK.
    if (keyfile != m_openedKeyfile && std::optional<QString>(keyfile) != m_newKeyfile) {
        m_newKeyfile = keyfile;
        m_status->setText(keyfile.isEmpty()
                              ? tr("The keyfile was cleared: the list will open without one. Press OK again to "
                                   "write it so.")
                              : tr("Another keyfile: the list will open only with %1. Press OK again to write it "
                                   "so.")
                                    .arg(keyfile));
        return;
    }
    if (!m_exists && QFileInfo::exists(m_path)) {
        m_status->setText(tr("A list appeared at %1 meanwhile: it is left as it is.").arg(m_path));
        return;
    }
    if (m_damaged) {
        QString backup = m_path + QStringLiteral(".damaged");
        for (int i = 1; QFileInfo::exists(backup); ++i)
            backup = m_path + QStringLiteral(".damaged-%1").arg(i);
        if (!QFile::copy(m_path, backup)) {
            m_status->setText(tr("The damaged list could not be kept as %1: nothing was written.").arg(backup));
            return;
        }
    }
    const QList<pea::PasswordEntry> entries = shownEntries();
    if (!pea::writePasswordList(m_path, key, entries)) {
        m_status->setText(tr("%1 could not be written.").arg(m_path));
        return;
    }
    m_entries = entries;
    m_damaged = false;
    m_openedKeyfile = keyfile;
    QDialog::accept();
}

} // namespace ceazip::app
