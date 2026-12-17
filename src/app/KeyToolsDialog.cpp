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

#include "app/KeyToolsDialog.h"

#include "core/RandomSecrets.h"
#include "core/Secret.h"

#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

// A read-only field and a button that copies it.
QWidget *withCopy(QLineEdit *field, const QString &name, QWidget *parent)
{
    field->setReadOnly(true);
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(field, 1);
    auto *copy = new QPushButton(QObject::tr("Copy"), row);
    copy->setObjectName(name);
    QObject::connect(copy, &QPushButton::clicked, field, [field]() {
        if (!field->text().isEmpty())
            QGuiApplication::clipboard()->setText(field->text());
    });
    layout->addWidget(copy);
    return row;
}

} // namespace

KeyToolsDialog::KeyToolsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Keyfiles and passwords"));

    auto *passwordBox = new QGroupBox(tr("Suggest a password"), this);
    m_length = new QSpinBox(passwordBox);
    m_length->setObjectName(QStringLiteral("length"));
    m_length->setRange(4, 64);
    m_length->setValue(12);
    m_lettersAndDigits = new QCheckBox(tr("Limit characters to letters and numbers"), passwordBox);
    m_lettersAndDigits->setObjectName(QStringLiteral("lettersAndDigits"));
    auto *suggestButton = new QPushButton(tr("&Suggest"), passwordBox);
    suggestButton->setObjectName(QStringLiteral("suggest"));
    connect(suggestButton, &QPushButton::clicked, this, &KeyToolsDialog::suggest);
    m_password = new QLineEdit(passwordBox);
    m_password->setObjectName(QStringLiteral("password"));
    auto *passwordForm = new QFormLayout(passwordBox);
    auto *lengthRow = new QHBoxLayout;
    lengthRow->addWidget(m_length);
    lengthRow->addWidget(suggestButton);
    lengthRow->addStretch();
    passwordForm->addRow(tr("Length:"), lengthRow);
    passwordForm->addRow(QString(), m_lettersAndDigits);
    passwordForm->addRow(tr("Password:"), withCopy(m_password, QStringLiteral("copyPassword"), passwordBox));

    auto *keyfileBox = new QGroupBox(tr("Create a keyfile"), this);
    auto *keyfileText = new QLabel(tr("256 random bytes, to use as a keyfile instead of or with a password. Keep "
                                      "it safe: an archive made with it opens only with it."),
                                   keyfileBox);
    keyfileText->setWordWrap(true);
    auto *keyfileButton = new QPushButton(tr("Create &keyfile..."), keyfileBox);
    keyfileButton->setObjectName(QStringLiteral("createKeyfile"));
    connect(keyfileButton, &QPushButton::clicked, this, &KeyToolsDialog::createKeyfile);
    m_keyfileStatus = new QLabel(keyfileBox);
    m_keyfileStatus->setTextFormat(Qt::PlainText);
    m_keyfileStatus->setObjectName(QStringLiteral("keyfileStatus"));
    m_keyfileStatus->setWordWrap(true);
    auto *keyfileLayout = new QVBoxLayout(keyfileBox);
    keyfileLayout->addWidget(keyfileText);
    auto *keyfileRow = new QHBoxLayout;
    keyfileRow->addWidget(keyfileButton);
    keyfileRow->addWidget(m_keyfileStatus, 1);
    keyfileLayout->addLayout(keyfileRow);

    auto *hashBox = new QGroupBox(tr("Password from a file"), this);
    auto *hashText = new QLabel(tr("The file's hash, as CeaZip and PeaZip put a keyfile's before a password: any "
                                   "file can stand for a password this way."),
                                hashBox);
    hashText->setWordWrap(true);
    auto *fromFileButton = new QPushButton(tr("Choose &file..."), hashBox);
    fromFileButton->setObjectName(QStringLiteral("fromFile"));
    connect(fromFileButton, &QPushButton::clicked, this, &KeyToolsDialog::passwordFromFile);
    m_hashPassword = new QLineEdit(hashBox);
    m_hashPassword->setObjectName(QStringLiteral("hashPassword"));
    auto *hashLayout = new QVBoxLayout(hashBox);
    hashLayout->addWidget(hashText);
    auto *hashRow = new QHBoxLayout;
    hashRow->addWidget(fromFileButton);
    hashRow->addWidget(withCopy(m_hashPassword, QStringLiteral("copyHashPassword"), hashBox), 1);
    hashLayout->addLayout(hashRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(passwordBox);
    layout->addWidget(keyfileBox);
    layout->addWidget(hashBox);
    layout->addWidget(buttons);
    resize(560, sizeHint().height());
}

void KeyToolsDialog::suggest()
{
    m_password->setText(core::randomPassword(m_length->value(), m_lettersAndDigits->isChecked()
                                                                    ? core::PasswordCharacters::LettersAndDigits
                                                                    : core::PasswordCharacters::Printable));
}

void KeyToolsDialog::createKeyfile()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Create keyfile"),
                                                      QDir::home().filePath(QStringLiteral("KeyFile")));
    if (path.isEmpty())
        return;
    QString error;
    if (!core::writeKeyfile(path, &error)) {
        QMessageBox::warning(this, tr("Create keyfile"),
                             tr("%1 could not be written: %2").arg(QFileInfo(path).fileName(), error));
        return;
    }
    m_keyfileStatus->setText(tr("Created %1.").arg(path));
}

void KeyToolsDialog::passwordFromFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Password from a file"), QDir::homePath());
    if (path.isEmpty())
        return;
    const std::optional<QString> hash = core::keyfileHash(path);
    if (!hash) {
        QMessageBox::warning(this, tr("Password from a file"),
                             tr("%1 could not be read.").arg(QFileInfo(path).fileName()));
        return;
    }
    m_hashPassword->setText(*hash);
}

} // namespace ceazip::app
