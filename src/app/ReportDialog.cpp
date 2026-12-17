// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the report of checksums
//
// Translated to C++/Qt 6 from PeaZip's unitreport.pas (FormReport)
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

#include "app/ReportDialog.h"

#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QDir>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

bool writeText(QWidget *parent, const QString &path, const QString &text)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) >= 0 && file.commit())
        return true;
    QMessageBox::warning(parent, QObject::tr("Save"),
                         QObject::tr("%1 could not be written: %2").arg(QFileInfo(path).fileName(), file.errorString()));
    return false;
}

} // namespace

ReportDialog::ReportDialog(const QString &title, const core::ChecksumReport &report, const QString &folder,
                           QWidget *parent)
    : QDialog(parent)
    , m_report(report)
    , m_folder(folder)
{
    setWindowTitle(title);
    m_table = new QTableWidget(int(report.rows.size()), int(report.algorithms.size()) + 2, this);
    m_table->setObjectName(QStringLiteral("table"));
    QStringList header{tr("File"), tr("Size")};
    header << report.algorithms;
    m_table->setHorizontalHeaderLabels(header);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_table->verticalHeader()->hide();
    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    for (int r = 0; r < report.rows.size(); ++r) {
        const core::ChecksumRow &row = report.rows.at(r);
        m_table->setItem(r, 0, new QTableWidgetItem(row.path));
        auto *size = new QTableWidgetItem(QLocale().toString(row.size));
        size->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_table->setItem(r, 1, size);
        for (int a = 0; a < report.algorithms.size(); ++a) {
            auto *hash = new QTableWidgetItem(row.hashes.value(report.algorithms.at(a)));
            hash->setFont(mono);
            m_table->setItem(r, a + 2, hash);
        }
    }
    m_table->resizeColumnsToContents();

    auto *notes = new QLabel(report.notes.join(QLatin1Char('\n')), this);
    notes->setTextFormat(Qt::PlainText);
    notes->setObjectName(QStringLiteral("notes"));
    notes->setTextInteractionFlags(Qt::TextSelectableByMouse);
    notes->setWordWrap(true);

    auto *copy = new QPushButton(tr("&Copy"), this);
    copy->setObjectName(QStringLiteral("copy"));
    copy->setToolTip(tr("The table, tab-separated, to paste into a spreadsheet."));
    connect(copy, &QPushButton::clicked, this,
            [this]() { QGuiApplication::clipboard()->setText(m_report.text(core::ReportFormat::Tsv)); });
    auto *save = new QPushButton(tr("&Save report..."), this);
    save->setObjectName(QStringLiteral("saveReport"));
    connect(save, &QPushButton::clicked, this, &ReportDialog::saveReport);
    m_algorithm = new QComboBox(this);
    m_algorithm->setObjectName(QStringLiteral("hashAlgorithm"));
    m_algorithm->addItems(report.algorithms);
    if (const int sha256 = m_algorithm->findText(QStringLiteral("SHA256")); sha256 >= 0)
        m_algorithm->setCurrentIndex(sha256);
    auto *saveHashes = new QPushButton(tr("Save &hashes..."), this);
    saveHashes->setObjectName(QStringLiteral("saveHashes"));
    saveHashes->setToolTip(tr("One algorithm's hashes as a list: sha256sum -c and the like check SHA and MD5 "
                              "lists; CRC lists have the size too, as PeaZip's."));
    saveHashes->setEnabled(!report.algorithms.isEmpty() && !report.rows.isEmpty());
    connect(saveHashes, &QPushButton::clicked, this, &ReportDialog::saveHashes);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *row = new QHBoxLayout;
    row->addWidget(copy);
    row->addWidget(save);
    row->addSpacing(12);
    row->addWidget(m_algorithm);
    row->addWidget(saveHashes);
    row->addStretch();
    row->addWidget(buttons);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_table, 1);
    layout->addWidget(notes);
    layout->addLayout(row);
    resize(900, 420);
}

void ReportDialog::saveReport()
{
    const QString txt = tr("Text, tab-separated (*.txt)");
    const QString tsv = tr("Tab-separated values (*.tsv)");
    const QString comma = tr("Comma-separated values (*.csv)");
    const QString semicolon = tr("Semicolon-separated values (*.csv)");
    QString filter = tsv;
    QString path = QFileDialog::getSaveFileName(this, tr("Save report"), QDir(m_folder).filePath(tr("checksums.tsv")),
                                                QStringList{txt, tsv, comma, semicolon}.join(QStringLiteral(";;")),
                                                &filter);
    if (path.isEmpty())
        return;
    const core::ReportFormat chosen = filter == txt         ? core::ReportFormat::Txt
                                      : filter == comma     ? core::ReportFormat::CsvComma
                                      : filter == semicolon ? core::ReportFormat::CsvSemicolon
                                                            : core::ReportFormat::Tsv;
    const core::ReportFormat format = core::reportFormatFor(path, chosen);
    writeText(this, path, m_report.text(format));
}

void ReportDialog::saveHashes()
{
    // save_hashfn: named after the algorithm, beside the files.
    const QString algorithm = m_algorithm->currentText();
    if (algorithm.isEmpty() || m_report.rows.isEmpty())
        return;
    const QString path = QFileDialog::getSaveFileName(this, tr("Save hashes"),
                                                      QDir(m_folder).filePath(algorithm + QStringLiteral(".txt")));
    if (path.isEmpty())
        return;
    writeText(this, path, m_report.hashList(algorithm, QFileInfo(path).absolutePath()));
}

} // namespace ceazip::app
