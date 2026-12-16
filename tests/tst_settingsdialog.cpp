// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/SettingsDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/SettingsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QTest>

using namespace ceazip;

class TestSettingsDialog : public QObject
{
    Q_OBJECT

private slots:
    // Shows the settings as they are, and gives back what was changed.
    void showsAndReturns()
    {
        app::SettingsChoice current;
        current.languageFile = QStringLiteral("default.txt");
        current.theme = core::Theme::System;
        current.layout.sidePanel = false;
        current.archiveView = core::ArchiveView::Browse;
        current.browsePackages = true;
        current.saveHistory = true;
        current.overwrite = core::OverwritePolicy::Skip;
        const QList<app::LanguageChoice> languages = {{QStringLiteral("English (built in)"), QStringLiteral("default.txt")},
                                                      {QStringLiteral("Italiano"), QStringLiteral("it.txt")}};
        app::SettingsDialog dialog(current, languages, QStringLiteral("/usr/bin/7z"));
        auto *language = dialog.findChild<QComboBox *>(QStringLiteral("language"));
        auto *theme = dialog.findChild<QComboBox *>(QStringLiteral("theme"));
        auto *view = dialog.findChild<QComboBox *>(QStringLiteral("archiveView"));
        auto *overwrite = dialog.findChild<QComboBox *>(QStringLiteral("overwrite"));
        QVERIFY(language && theme && view && overwrite);
        QCOMPARE(language->count(), 2);
        QCOMPARE(language->currentText(), QStringLiteral("English (built in)"));
        QVERIFY(!dialog.findChild<QCheckBox *>(QStringLiteral("sidePanel"))->isChecked());
        QVERIFY(dialog.findChild<QCheckBox *>(QStringLiteral("toolBar"))->isChecked());
        QVERIFY(dialog.findChild<QCheckBox *>(QStringLiteral("browsePackages"))->isChecked());
        QVERIFY(dialog.findChild<QLabel *>(QStringLiteral("sevenZip"))->text().contains(QStringLiteral("/usr/bin/7z")));
        QCOMPARE(dialog.choice(), current);

        language->setCurrentIndex(1);
        theme->setCurrentIndex(theme->findData(int(core::Theme::Dark)));
        view->setCurrentIndex(view->findData(int(core::ArchiveView::Flat)));
        overwrite->setCurrentIndex(overwrite->findData(int(core::OverwritePolicy::RenameExisting)));
        dialog.findChild<QCheckBox *>(QStringLiteral("statusBar"))->setChecked(false);
        dialog.findChild<QCheckBox *>(QStringLiteral("saveHistory"))->setChecked(false);
        const app::SettingsChoice chosen = dialog.choice();
        QCOMPARE(chosen.languageFile, QStringLiteral("it.txt"));
        QCOMPARE(chosen.theme, core::Theme::Dark);
        QCOMPARE(chosen.archiveView, core::ArchiveView::Flat);
        QCOMPARE(chosen.overwrite, core::OverwritePolicy::RenameExisting);
        QVERIFY(!chosen.layout.statusBar && !chosen.layout.sidePanel && chosen.layout.toolBar);
        QVERIFY(!chosen.saveHistory);
        QVERIFY(chosen.browsePackages);
    }

    // A saved language no longer offered (its file gone): kept as it is,
    // not turned into English.
    void missingLanguageKept()
    {
        app::SettingsChoice current;
        current.languageFile = QStringLiteral("gone.txt");
        app::SettingsDialog dialog(current, {{QStringLiteral("English (built in)"), QStringLiteral("default.txt")}},
                                   QString());
        QCOMPARE(dialog.choice().languageFile, QStringLiteral("gone.txt"));
    }

    // No 7-Zip: said so.
    void noSevenZip()
    {
        app::SettingsDialog dialog(app::SettingsChoice{}, {}, QString());
        QVERIFY(!dialog.findChild<QLabel *>(QStringLiteral("sevenZip"))->text().isEmpty());
    }
};

QTEST_MAIN(TestSettingsDialog)
#include "tst_settingsdialog.moc"
