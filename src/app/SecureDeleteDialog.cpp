// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Secure delete dialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// After PeaZip's delete confirmation and erase modes (peach.pas, by
// Giorgio Tani, https://github.com/peazip/PeaZip, revision a0fcc32;
// LGPL-3.0-or-later).

#include "app/SecureDeleteDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace ceazip::app {

SecureDeleteDialog::SecureDeleteDialog(const QStringList &paths, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Delete"));

    auto *warning = new QLabel(tr("These will be deleted, with all that folders hold. "
                                  "Except with Move to trash, this cannot be undone."),
                               this);
    warning->setWordWrap(true);

    auto *items = new QLabel(paths.join(QLatin1Char('\n')), this);
    items->setTextFormat(Qt::PlainText);
    items->setObjectName(QStringLiteral("items"));
    items->setTextInteractionFlags(Qt::TextSelectableByMouse);
    items->setTextFormat(Qt::PlainText);
    auto *scroll = new QScrollArea(this);
    scroll->setWidget(items);
    scroll->setWidgetResizable(true);
    scroll->setMaximumHeight(160);

    // PeaZip's erase modes and passes.
    m_level = new QComboBox(this);
    m_level->setObjectName(QStringLiteral("level"));
    m_level->addItem(tr("Move to trash"), QStringLiteral("RECYCLE"));
    m_level->addItem(tr("Delete"), QStringLiteral("QUICK"));
    m_level->addItem(tr("Overwrite with zeros, then delete"), QStringLiteral("ZERO"));
    m_level->addItem(tr("Secure delete: 1 random pass"), QStringLiteral("VERY_FAST"));
    m_level->addItem(tr("Secure delete: 2 random passes"), QStringLiteral("FAST"));
    m_level->addItem(tr("Secure delete: zeros, ones, 1 random pass, renamed first"), QStringLiteral("MEDIUM"));
    m_level->addItem(tr("Secure delete: zeros, ones, 2 random passes, renamed first"), QStringLiteral("SLOW"));
    m_level->addItem(tr("Secure delete: zeros, ones, 3 random passes, renamed first"), QStringLiteral("VERY_SLOW"));
    m_level->setCurrentIndex(m_level->findData(QStringLiteral("VERY_FAST")));

    auto *note = new QLabel(tr("Overwriting cannot reach copies kept elsewhere: on SSDs, on file "
                               "systems that copy on write or journal data (Btrfs, ZFS, ext4 with "
                               "data=journal), in snapshots and in backups, old data may survive. "
                               "Files with other hard links, and other file systems mounted inside "
                               "a folder, are left."),
                            this);
    note->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *remove = buttons->addButton(tr("Delete"), QDialogButtonBox::AcceptRole);
    QPushButton *cancel = buttons->addButton(QDialogButtonBox::Cancel);
    remove->setAutoDefault(false);
    cancel->setDefault(true);
    cancel->setFocus();
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *form = new QFormLayout;
    form->addRow(tr("How:"), m_level);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(warning);
    layout->addWidget(scroll);
    layout->addLayout(form);
    layout->addWidget(note);
    layout->addWidget(buttons);
}

QString SecureDeleteDialog::level() const
{
    return m_level->currentData().toString();
}

} // namespace ceazip::app
