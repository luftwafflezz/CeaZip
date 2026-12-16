// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the settings screen
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (the Options tab of the
// main form) (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-16. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#pragma once

#include "core/Settings.h"
#include "core/backends/SevenZipCommand.h"

#include <QDialog>
#include <QList>

class QCheckBox;
class QComboBox;

namespace ceazip::app {

// The settings the screen shows and changes.
struct SettingsChoice
{
    QString languageFile;
    core::Theme theme = core::Theme::System;
    core::Layout layout;
    core::ArchiveView archiveView = core::ArchiveView::Browse;
    bool browsePackages = true;
    bool saveHistory = true;
    core::OverwritePolicy overwrite = core::OverwritePolicy::Skip;
    bool operator==(const SettingsChoice &) const = default;
};

// A language to offer: its name, and its file in the language folders.
struct LanguageChoice
{
    QString label;
    QString fileName;
};

// Options > Settings: CeaZip's settings in one place (PeaZip keeps them in
// a tab of its main window). sevenZip: the 7-Zip found, or empty.
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    SettingsDialog(const SettingsChoice &current, const QList<LanguageChoice> &languages, const QString &sevenZip,
                   QWidget *parent = nullptr);

    SettingsChoice choice() const;

private:
    QComboBox *m_language = nullptr;
    QComboBox *m_theme = nullptr;
    QComboBox *m_archiveView = nullptr;
    QComboBox *m_overwrite = nullptr;
    QCheckBox *m_browsePackages = nullptr;
    QCheckBox *m_saveHistory = nullptr;
    QCheckBox *m_toolBar = nullptr;
    QCheckBox *m_navigationBar = nullptr;
    QCheckBox *m_sidePanel = nullptr;
    QCheckBox *m_statusBar = nullptr;
};

} // namespace ceazip::app
