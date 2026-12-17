// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the archive comment dialog
//
// Translated to C++/Qt 6 from PeaZip's unitcomment.pas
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

#include "app/CommentDialog.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QTextDocument>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

QString withLineFeeds(QString text)
{
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text;
}

} // namespace

CommentDialog::CommentDialog(const QString &archiveName, const QString &comment, QWidget *parent)
    : QDialog(parent)
    , m_original(withLineFeeds(comment))
{
    setWindowTitle(tr("Comment | %1").arg(archiveName));
    m_edit = new QPlainTextEdit(m_original, this);
    m_edit->setObjectName(QStringLiteral("comment"));
    m_shown = CommentDialog::comment();
    m_note = new QLabel(this);
    m_note->setTextFormat(Qt::PlainText); // It may show names.
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setWordWrap(true);
    m_note->setVisible(false);

    auto *loadButton = new QPushButton(tr("Load from file..."), this);
    connect(loadButton, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, tr("Load comment"), QDir::homePath(),
                                                          tr("Text files (*.txt);;All files (*)"));
        if (!path.isEmpty() && !load(path))
            QMessageBox::warning(this, tr("Comment"), tr("%1 could not be read.").arg(path));
    });
    auto *saveButton = new QPushButton(tr("Save to file..."), this);
    connect(saveButton, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getSaveFileName(this, tr("Save comment"), QDir::homePath(),
                                                          tr("Text files (*.txt)"));
        if (!path.isEmpty() && !save(path))
            QMessageBox::warning(this, tr("Comment"), tr("%1 could not be written.").arg(path));
    });
    auto *resetButton = new QPushButton(tr("Reset"), this);
    connect(resetButton, &QPushButton::clicked, this, &CommentDialog::reset);
    m_editButtons = new QWidget(this);
    auto *row = new QHBoxLayout(m_editButtons);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(loadButton);
    row->addWidget(resetButton);
    row->addStretch(1);
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_editButtons, 1);
    bottom->addWidget(saveButton);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &CommentDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &CommentDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_note);
    layout->addWidget(m_edit, 1);
    layout->addLayout(bottom);
    layout->addWidget(buttons);
    resize(520, 360);
}

QString CommentDialog::comment() const
{
    // Raw: toPlainText() would make no-break spaces plain ones.
    QString text = m_edit->document()->toRawText();
    text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    return text;
}

bool CommentDialog::changed() const
{
    // Against what the editor made of the comment: OK on an untouched one
    // changes nothing.
    return comment() != m_shown;
}

void CommentDialog::setReadOnly(const QString &why)
{
    m_edit->setReadOnly(true);
    m_editButtons->setEnabled(false);
    m_note->setText(why);
    m_note->setVisible(true);
}

void CommentDialog::reset()
{
    m_edit->setPlainText(m_original);
}

bool CommentDialog::load(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    QString text = QString::fromUtf8(file.readAll());
    if (file.error() != QFileDevice::NoError)
        return false;
    // commentfromfile: the lines, without a line break after the last.
    text = withLineFeeds(text);
    if (text.endsWith(QLatin1Char('\n')))
        text.chop(1);
    m_edit->setPlainText(text);
    return true;
}

bool CommentDialog::save(const QString &path) const
{
    QSaveFile file(path);
    const QByteArray bytes = comment().toUtf8();
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

} // namespace ceazip::app
