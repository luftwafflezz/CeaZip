// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Select... dialog
//
// Translated to C++/Qt 6 from PeaZip's unitselect.pas and peach.pas (advancedselect)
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

#include "app/SelectDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QPushButton>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

constexpr int kSizeChoices = 12;
constexpr int kFirstSize = int(core::SelectBy::Empty);

} // namespace

SelectDialog::SelectDialog(bool packedSizes, int byIndex, int modeIndex, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Select"));
    // In SelectBy's order (PeaZip's): items like the current one.
    m_by = new QComboBox(this);
    m_by->setObjectName(QStringLiteral("selectBy"));
    const QString date = tr("Date | %1");
    m_by->addItems({tr("Type"), tr("Starting with"), tr("Starting with (match case)"), tr("Attributes"),
                    date.arg(tr("this year")), date.arg(tr("this month")), date.arg(tr("this week")),
                    date.arg(tr("today")), date.arg(tr("this hour")), date.arg(tr("same year")),
                    date.arg(tr("same month")), date.arg(tr("same week")), date.arg(tr("same day")),
                    date.arg(tr("same hour")), date.arg(tr("more recent")), date.arg(tr("more recent or equal")),
                    date.arg(tr("equal")), date.arg(tr("equal or older")), date.arg(tr("older"))});
    // The size choices, from SelectBy::Empty to SelectBy::Larger, in order.
    const auto sizeChoices = [](const QString &what) {
        const QString like = tr("%1 | %2");
        return QStringList{like.arg(what, tr("0 B")),
                           like.arg(what, tr("up to 100 KB")),
                           like.arg(what, tr("100 KB .. 10 MB")),
                           like.arg(what, tr("10 MB .. 100 MB")),
                           like.arg(what, tr("over 100 MB")),
                           like.arg(what, tr("similar (10%)")),
                           like.arg(what, tr("similar (50%)")),
                           like.arg(what, tr("smaller")),
                           like.arg(what, tr("smaller or equal")),
                           like.arg(what, tr("equal")),
                           like.arg(what, tr("larger or equal")),
                           like.arg(what, tr("larger"))};
    };
    m_by->addItems(sizeChoices(tr("Size")));
    if (packedSizes)
        m_by->addItems(sizeChoices(tr("Packed size")));
    // A packed size choice made in an archive: the same by size here.
    if (!packedSizes && byIndex >= kFirstSize + kSizeChoices)
        byIndex -= kSizeChoices;
    m_by->setCurrentIndex(byIndex >= 0 && byIndex < m_by->count() ? byIndex : 0);
    m_by->setToolTip(tr("Compared with the current item"));

    m_mode = new QComboBox(this);
    m_mode->setObjectName(QStringLiteral("selectMode"));
    m_mode->addItems({tr("Select"), tr("Add to selection"), tr("Remove from selection")});
    m_mode->setCurrentIndex(modeIndex >= 0 && modeIndex < m_mode->count() ? modeIndex : 0);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *all = buttons->addButton(tr("Select all"), QDialogButtonBox::ActionRole);
    all->setObjectName(QStringLiteral("all"));
    QPushButton *invert = buttons->addButton(tr("Invert selection"), QDialogButtonBox::ActionRole);
    invert->setObjectName(QStringLiteral("invert"));
    connect(all, &QPushButton::clicked, this, [this]() {
        m_choice = Choice::All;
        accept();
    });
    connect(invert, &QPushButton::clicked, this, [this]() {
        m_choice = Choice::Invert;
        accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        m_choice = Choice::By;
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &SelectDialog::reject);

    auto *form = new QFormLayout;
    form->addRow(tr("Like the current item, by:"), m_by);
    form->addRow(tr("And:"), m_mode);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

core::SelectBy SelectDialog::by() const
{
    const int index = m_by->currentIndex();
    // The packed size choices repeat the size ones.
    if (index >= kFirstSize + kSizeChoices)
        return core::SelectBy(index - kSizeChoices);
    return core::SelectBy(index);
}

core::SizeOf SelectDialog::sizeOf() const
{
    return m_by->currentIndex() >= kFirstSize + kSizeChoices ? core::SizeOf::Packed : core::SizeOf::Size;
}

core::SelectMode SelectDialog::mode() const
{
    return core::SelectMode(m_mode->currentIndex());
}

int SelectDialog::byIndex() const
{
    return m_by->currentIndex();
}

int SelectDialog::modeIndex() const
{
    return m_mode->currentIndex();
}

} // namespace ceazip::app
