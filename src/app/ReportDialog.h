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

#pragma once

#include "core/ChecksumReport.h"

#include <QDialog>

class QComboBox;
class QTableWidget;

namespace ceazip::app {

// FormReport for checksums: the table, its notes, and saving it (txt,
// tsv, csv) or one algorithm's hashes as a list sha256sum and the like
// check.
class ReportDialog : public QDialog
{
    Q_OBJECT

public:
    // folder: where the check ran, where saving starts.
    ReportDialog(const QString &title, const core::ChecksumReport &report, const QString &folder,
                 QWidget *parent = nullptr);

private:
    void saveReport();
    void saveHashes();

    core::ChecksumReport m_report;
    QString m_folder;
    QTableWidget *m_table = nullptr;
    QComboBox *m_algorithm = nullptr;
};

} // namespace ceazip::app
