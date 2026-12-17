// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the name input dialog
//
// Translated to C++/Qt 6 from PeaZip's unitinput.pas and peach.pas (pInputQuery)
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

#include "app/InputDialog.h"

#include "core/NameEdits.h"

#include <QDateTime>
#include <functional>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace ceazip::app {

InputDialog::InputDialog(const QString &title, const QString &prompt, const QString &text, QWidget *parent)
    : QDialog(parent)
    , m_original(text)
{
    setWindowTitle(title);
    auto *label = new QLabel(prompt, this);
    label->setTextFormat(Qt::PlainText);
    m_edit = new QLineEdit(text, this);
    m_edit->setObjectName(QStringLiteral("text"));
    label->setBuddy(m_edit);
    m_edit->selectAll();
    m_warning = new QLabel(this);
    m_warning->setObjectName(QStringLiteral("warning"));
    m_warning->setWordWrap(true);
    m_warning->setVisible(false);
    connect(m_edit, &QLineEdit::textEdited, m_warning, [this]() { m_warning->setVisible(false); });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &InputDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &InputDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addWidget(m_edit);
    layout->addWidget(m_warning);
    layout->addWidget(buttons);
    setMinimumWidth(420);
}

void InputDialog::setRenameTools(const QString &folderPath, bool folder)
{
    auto *row = new QHBoxLayout;
    const auto tool = [this, row](const QString &name, const QString &text, const QString &tip,
                                  std::function<QString(const QString &)> change) {
        auto *button = new QToolButton(this);
        button->setObjectName(name);
        button->setText(text);
        button->setToolTip(tip);
        connect(button, &QToolButton::clicked, this, [this, change]() { m_edit->setText(change(m_edit->text())); });
        row->addWidget(button);
        return button;
    };
    tool(QStringLiteral("lower"), tr("abc"), tr("Lower case"), [](const QString &s) { return s.toLower(); });
    tool(QStringLiteral("upper"), tr("ABC"), tr("Upper case"), [](const QString &s) { return s.toUpper(); });
    const auto stamp = [folder](core::TimestampStyle style) {
        return [folder, style](const QString &s) {
            return core::withTimestamp(s, folder, style, QDateTime::currentDateTime());
        };
    };
    QToolButton *timestamp = tool(QStringLiteral("timestamp"), tr("Timestamp"),
                                  tr("Add the date and time (the menu has other styles)"),
                                  stamp(core::TimestampStyle::AfterWithTime));
    auto *styles = new QMenu(timestamp);
    const QList<std::pair<QString, core::TimestampStyle>> choices = {
        {tr("name.yyyymmdd.hhmmss"), core::TimestampStyle::AfterWithTime},
        {tr("name.yyyymmdd"), core::TimestampStyle::After},
        {tr("yyyymmdd.hhmmss.name"), core::TimestampStyle::BeforeWithTime},
        {tr("yyyymmdd.name"), core::TimestampStyle::Before},
    };
    for (const auto &[text, style] : choices) {
        const auto change = stamp(style);
        styles->addAction(text, this, [this, change]() { m_edit->setText(change(m_edit->text())); });
    }
    timestamp->setMenu(styles);
    timestamp->setPopupMode(QToolButton::MenuButtonPopup);
    tool(QStringLiteral("folderBefore"), tr("Folder - name"), tr("Put the folder's name before"),
         [folder, folderPath](const QString &s) { return core::withFolderName(s, folder, folderPath, true); });
    tool(QStringLiteral("folderAfter"), tr("Name - folder"), tr("Put the folder's name after"),
         [folder, folderPath](const QString &s) { return core::withFolderName(s, folder, folderPath, false); });
    row->addStretch();
    tool(QStringLiteral("reset"), tr("Reset"), tr("Back to the name as it was"),
         [this](const QString &) { return m_original; });
    static_cast<QVBoxLayout *>(layout())->insertLayout(2, row);
}

QString InputDialog::text() const
{
    return m_edit->text();
}

void InputDialog::accept()
{
    if (!core::isValidFileName(text())) {
        m_warning->setText(tr("A name cannot be empty, \".\" or \"..\", or hold control characters, / \\ * ? < > | "
                              "or seven spaces in a row."));
        m_warning->setVisible(true);
        m_edit->setFocus();
        return;
    }
    QDialog::accept();
}

} // namespace ceazip::app
