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

#include "app/SettingsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace ceazip::app {

namespace {

QCheckBox *checkBox(const QString &text, const char *name, bool checked, QWidget *parent)
{
    auto *box = new QCheckBox(text, parent);
    box->setObjectName(QLatin1String(name));
    box->setChecked(checked);
    return box;
}

QComboBox *comboBox(const char *name, const QList<std::pair<QString, int>> &items, int current, QWidget *parent)
{
    auto *box = new QComboBox(parent);
    box->setObjectName(QLatin1String(name));
    for (const auto &[text, value] : items)
        box->addItem(text, value);
    box->setCurrentIndex(std::max(0, box->findData(current)));
    return box;
}

} // namespace

SettingsDialog::SettingsDialog(const SettingsChoice &current, const QList<LanguageChoice> &languages,
                               const QString &sevenZip, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Settings"));

    auto *general = new QGroupBox(tr("General"), this);
    m_language = new QComboBox(general);
    m_language->setObjectName(QStringLiteral("language"));
    for (const LanguageChoice &language : languages)
        m_language->addItem(language.label, language.fileName);
    // A saved language not offered (its file gone) stays as it is.
    if (m_language->findData(current.languageFile) < 0)
        m_language->addItem(tr("%1 (not found)").arg(current.languageFile), current.languageFile);
    m_language->setCurrentIndex(m_language->findData(current.languageFile));
    m_language->setToolTip(tr("Changed when CeaZip starts again."));
    m_theme = comboBox("theme",
                       {{tr("As the desktop"), int(core::Theme::System)},
                        {tr("Light"), int(core::Theme::Light)},
                        {tr("Dark"), int(core::Theme::Dark)}},
                       int(current.theme), general);
    m_saveHistory = checkBox(tr("Save history data (recent archives and folders)"), "saveHistory",
                             current.saveHistory, general);
    auto *generalForm = new QFormLayout(general);
    generalForm->addRow(tr("Language:"), m_language);
    generalForm->addRow(tr("Theme:"), m_theme);
    generalForm->addRow(m_saveHistory);

    auto *layout = new QGroupBox(tr("Window"), this);
    m_toolBar = checkBox(tr("Toolbar"), "toolBar", current.layout.toolBar, layout);
    m_navigationBar = checkBox(tr("Address bar"), "navigationBar", current.layout.navigationBar, layout);
    m_sidePanel = checkBox(tr("Side panel"), "sidePanel", current.layout.sidePanel, layout);
    m_statusBar = checkBox(tr("Status bar"), "statusBar", current.layout.statusBar, layout);
    auto *layoutBox = new QVBoxLayout(layout);
    for (QCheckBox *box : {m_toolBar, m_navigationBar, m_sidePanel, m_statusBar})
        layoutBox->addWidget(box);

    auto *archives = new QGroupBox(tr("Archives"), this);
    m_archiveView = comboBox("archiveView",
                             {{tr("Browse, one folder at a time"), int(core::ArchiveView::Browse)},
                              {tr("Flat, every item with its path"), int(core::ArchiveView::Flat)}},
                             int(current.archiveView), archives);
    m_overwrite = comboBox("overwrite",
                           {{tr("Skip existing files"), int(core::OverwritePolicy::Skip)},
                            {tr("Rename the extracted files"), int(core::OverwritePolicy::RenameExtracted)},
                            {tr("Rename the existing files"), int(core::OverwritePolicy::RenameExisting)},
                            {tr("Overwrite existing files"), int(core::OverwritePolicy::Overwrite)}},
                           int(current.overwrite), archives);
    m_browsePackages = checkBox(tr("Browse non-canonical archive types (containers, disk images, installers,...)"),
                                "browsePackages", current.browsePackages, archives);
    auto *sevenZipLabel = new QLabel(sevenZip.isEmpty() ? tr("Not found: install 7-Zip (7zz, 7z or 7za).")
                                                        : sevenZip,
                                     archives);
    sevenZipLabel->setObjectName(QStringLiteral("sevenZip"));
    sevenZipLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *archivesForm = new QFormLayout(archives);
    archivesForm->addRow(tr("Archive view:"), m_archiveView);
    archivesForm->addRow(tr("When extracting:"), m_overwrite);
    archivesForm->addRow(m_browsePackages);
    archivesForm->addRow(tr("7-Zip:"), sevenZipLabel);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *main = new QVBoxLayout(this);
    main->addWidget(general);
    main->addWidget(layout);
    main->addWidget(archives);
    main->addWidget(buttons);
}

SettingsChoice SettingsDialog::choice() const
{
    SettingsChoice chosen;
    chosen.languageFile = m_language->currentData().toString();
    chosen.theme = core::Theme(m_theme->currentData().toInt());
    chosen.layout.toolBar = m_toolBar->isChecked();
    chosen.layout.navigationBar = m_navigationBar->isChecked();
    chosen.layout.sidePanel = m_sidePanel->isChecked();
    chosen.layout.statusBar = m_statusBar->isChecked();
    chosen.archiveView = core::ArchiveView(m_archiveView->currentData().toInt());
    chosen.browsePackages = m_browsePackages->isChecked();
    chosen.saveHistory = m_saveHistory->isChecked();
    chosen.overwrite = core::OverwritePolicy(m_overwrite->currentData().toInt());
    return chosen;
}

} // namespace ceazip::app
