// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/InputDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/InputDialog.h"

#include <QAbstractButton>
#include <QAction>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QRegularExpression>
#include <QTest>
#include <QToolButton>

using namespace ceazip;

class TestInputDialog : public QObject
{
    Q_OBJECT

private slots:
    // unitinput's rename tools: case, the folder's name, a timestamp,
    // and back to the name as it was.
    void renameTools()
    {
        app::InputDialog dialog(QStringLiteral("Rename"), QStringLiteral("New name:"), QStringLiteral("My File.txt"));
        dialog.setRenameTools(QStringLiteral("/home/u/Photos"), false);
        auto *edit = dialog.findChild<QLineEdit *>(QStringLiteral("text"));
        const auto click = [&dialog](const char *name) { dialog.findChild<QAbstractButton *>(QLatin1String(name))->click(); };
        click("lower");
        QCOMPARE(edit->text(), QStringLiteral("my file.txt"));
        click("upper");
        QCOMPARE(edit->text(), QStringLiteral("MY FILE.TXT"));
        click("reset");
        QCOMPARE(edit->text(), QStringLiteral("My File.txt"));
        click("folderBefore");
        QCOMPARE(edit->text(), QStringLiteral("Photos - My File.txt"));
        click("reset");
        click("folderAfter");
        QCOMPARE(edit->text(), QStringLiteral("My File - Photos.txt"));
        click("reset");
        click("timestamp");
        QVERIFY2(QRegularExpression(QStringLiteral("^My File\\.\\d{8}\\.\\d{6}\\.txt$")).match(edit->text()).hasMatch(),
                 qPrintable(edit->text()));
        // The other styles, from the button's menu.
        click("reset");
        auto *stamp = dialog.findChild<QToolButton *>(QStringLiteral("timestamp"));
        QCOMPARE(stamp->menu()->actions().size(), 4);
        stamp->menu()->actions().at(3)->trigger();
        QVERIFY2(QRegularExpression(QStringLiteral("^\\d{8}\\.My File\\.txt$")).match(edit->text()).hasMatch(),
                 qPrintable(edit->text()));
    }

    // Without rename tools (a new folder's name): none shown.
    void plainInput()
    {
        app::InputDialog dialog(QStringLiteral("New folder"), QStringLiteral("Name:"), QStringLiteral("New folder"));
        QVERIFY(!dialog.findChild<QAbstractButton *>(QStringLiteral("lower")));
        QCOMPARE(dialog.text(), QStringLiteral("New folder"));
    }

    // OK with a name CeaZip refuses: says why and stays open.
    void invalidNameStays()
    {
        app::InputDialog dialog(QStringLiteral("Rename"), QStringLiteral("New name:"), QStringLiteral("a"));
        dialog.findChild<QLineEdit *>(QStringLiteral("text"))->setText(QStringLiteral("a/b"));
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Rejected));
        QVERIFY(!dialog.findChild<QLabel *>(QStringLiteral("warning"))->text().isEmpty());
        dialog.findChild<QLineEdit *>(QStringLiteral("text"))->setText(QStringLiteral("  b.txt "));
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        // Spaces around the name are kept: they may be meant.
        QCOMPARE(dialog.text(), QStringLiteral("  b.txt "));
    }
};

QTEST_MAIN(TestInputDialog)
#include "tst_inputdialog.moc"
