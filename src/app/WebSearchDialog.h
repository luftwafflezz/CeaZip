// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the web search dialog
//
// Translated to C++/Qt 6 from PeaZip's unitweb.pas and peach.pas (run_websearch)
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

#include <QDialog>
#include <QList>
#include <QUrl>

class QCheckBox;
class QLineEdit;

namespace ceazip::app {

// PeaZip's web search: a text (an item's name), and the engines to search
// it with, one at a time unless "several" is checked.
class WebSearchDialog : public QDialog
{
    Q_OBJECT

public:
    // engines: indexes into core::webEngines() to check first (the
    // default engine when none).
    WebSearchDialog(const QString &query, const QList<int> &engines, bool several, QWidget *parent = nullptr);

    QList<int> engines() const;
    bool several() const;
    // The addresses to open, one an engine.
    QList<QUrl> urls() const;

private:
    void engineClicked(int index);
    void severalClicked();

    QLineEdit *m_query = nullptr;
    QCheckBox *m_several = nullptr;
    QList<QCheckBox *> m_engines;
};

} // namespace ceazip::app
