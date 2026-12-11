// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the advanced filters dialog
//
// Translated to C++/Qt 6 from PeaZip's unitadvf.pas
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

#include "app/FiltersDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

QStringList patterns(const QPlainTextEdit *edit)
{
    QStringList lines;
    const QStringList all = edit->toPlainText().split(QLatin1Char('\n'));
    for (const QString &line : all) {
        const QString pattern = line.trimmed();
        if (!pattern.isEmpty())
            lines << pattern;
    }
    return lines;
}

} // namespace

FiltersDialog::FiltersDialog(const core::Filters &filters, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Advanced filters"));
    m_use = new QCheckBox(tr("Use advanced filters"), this);
    m_use->setObjectName(QStringLiteral("useFilters"));
    m_use->setChecked(filters.enabled);

    auto *includeLabel = new QLabel(tr("Include only (when extracting), one wildcard a line, as *.txt:"), this);
    m_include = new QPlainTextEdit(filters.includeOnly.join(QLatin1Char('\n')), this);
    m_include->setObjectName(QStringLiteral("includeOnly"));
    m_includeRecursive = new QCheckBox(tr("Match in subfolders too (otherwise only names at the top)"), this);
    m_includeRecursive->setObjectName(QStringLiteral("includeRecursive"));
    m_includeRecursive->setChecked(filters.includeRecursive);

    auto *excludeLabel = new QLabel(tr("Exclude (when adding and extracting):"), this);
    m_exclude = new QPlainTextEdit(filters.exclude.join(QLatin1Char('\n')), this);
    m_exclude->setObjectName(QStringLiteral("exclude"));
    m_excludeRecursive = new QCheckBox(tr("Match in subfolders too (otherwise only names at the top)"), this);
    m_excludeRecursive->setObjectName(QStringLiteral("excludeRecursive"));
    m_excludeRecursive->setChecked(filters.excludeRecursive);

    auto *note = new QLabel(tr("A pattern is a name (*.txt, tmp) or a path from the top of what is added or "
                               "extracted (docs/*.txt). For archives 7-Zip reads and writes; selected items "
                               "are extracted without the include-only patterns, and opening a file from an "
                               "archive is not filtered."),
                            this);
    note->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *clear = buttons->addButton(tr("Clear"), QDialogButtonBox::ResetRole);
    clear->setObjectName(QStringLiteral("clear"));
    connect(clear, &QPushButton::clicked, this, [this]() {
        m_include->clear();
        m_exclude->clear();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &FiltersDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &FiltersDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_use);
    layout->addWidget(includeLabel);
    layout->addWidget(m_include);
    layout->addWidget(m_includeRecursive);
    layout->addWidget(excludeLabel);
    layout->addWidget(m_exclude);
    layout->addWidget(m_excludeRecursive);
    layout->addWidget(note);
    layout->addWidget(buttons);
}

core::Filters FiltersDialog::filters() const
{
    core::Filters filters;
    filters.enabled = m_use->isChecked();
    filters.includeOnly = patterns(m_include);
    filters.includeRecursive = m_includeRecursive->isChecked();
    filters.exclude = patterns(m_exclude);
    filters.excludeRecursive = m_excludeRecursive->isChecked();
    return filters;
}

} // namespace ceazip::app
