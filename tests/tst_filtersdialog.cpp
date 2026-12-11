// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/FiltersDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/FiltersDialog.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QTest>

using namespace ceazip;

class TestFiltersDialog : public QObject
{
    Q_OBJECT

private slots:
    void showsAndReturnsTheFilters()
    {
        core::Filters filters;
        filters.enabled = true;
        filters.includeOnly = {QStringLiteral("*.txt"), QStringLiteral("*.md")};
        filters.includeRecursive = false;
        filters.exclude = {QStringLiteral("tmp")};
        app::FiltersDialog dialog(filters);
        QVERIFY(dialog.findChild<QCheckBox *>(QStringLiteral("useFilters"))->isChecked());
        QCOMPARE(dialog.findChild<QPlainTextEdit *>(QStringLiteral("includeOnly"))->toPlainText(),
                 QStringLiteral("*.txt\n*.md"));
        QVERIFY(!dialog.findChild<QCheckBox *>(QStringLiteral("includeRecursive"))->isChecked());
        QCOMPARE(dialog.filters(), filters);
    }

    // One pattern a line; blank lines and surrounding spaces dropped.
    void linesArePatterns()
    {
        app::FiltersDialog dialog{core::Filters{}};
        dialog.findChild<QPlainTextEdit *>(QStringLiteral("exclude"))->setPlainText(QStringLiteral(" *.log \n\n tmp"));
        QCOMPARE(dialog.filters().exclude, (QStringList{QStringLiteral("*.log"), QStringLiteral("tmp")}));
    }

    void clear()
    {
        core::Filters filters;
        filters.enabled = true;
        filters.exclude = {QStringLiteral("x")};
        app::FiltersDialog dialog(filters);
        dialog.findChild<QAbstractButton *>(QStringLiteral("clear"))->click();
        QVERIFY(dialog.filters().exclude.isEmpty());
        QVERIFY(dialog.filters().includeOnly.isEmpty());
    }
};

QTEST_MAIN(TestFiltersDialog)
#include "tst_filtersdialog.moc"
