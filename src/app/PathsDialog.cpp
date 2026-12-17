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

#include "app/PathsDialog.h"

#include <QClipboard>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace ceazip::app {

PathsDialog::PathsDialog(const QStringList &lines, QWidget *parent)
    : QDialog(parent)
    , m_lines(lines)
{
    setWindowTitle(tr("Copy paths"));
    m_text = new QPlainTextEdit(this);
    m_text->setObjectName(QStringLiteral("paths"));
    m_text->setReadOnly(true);
    m_text->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_text->setPlainText(lines.join(QLatin1Char('\n')));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *copy = buttons->addButton(tr("&Copy all"), QDialogButtonBox::ActionRole);
    copy->setObjectName(QStringLiteral("copy"));
    copy->setDefault(true);
    connect(copy, &QPushButton::clicked, this, [this]() {
        // The lines as given: toPlainText() makes no-break spaces plain.
        QGuiApplication::clipboard()->setText(m_lines.join(QLatin1Char('\n')));
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_text);
    layout->addWidget(buttons);
    resize(640, 320);
}

} // namespace ceazip::app
