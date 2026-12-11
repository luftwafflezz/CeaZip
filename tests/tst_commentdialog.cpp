// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/CommentDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/CommentDialog.h"

#include <QFile>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip;

class TestCommentDialog : public QObject
{
    Q_OBJECT

private slots:
    void showsAndEditsTheComment()
    {
        app::CommentDialog dialog(QStringLiteral("a.zip"), QStringLiteral("line one\r\nline two"));
        QVERIFY(dialog.windowTitle().contains(QStringLiteral("a.zip")));
        auto *edit = dialog.findChild<QPlainTextEdit *>(QStringLiteral("comment"));
        QCOMPARE(edit->toPlainText(), QStringLiteral("line one\nline two"));
        // Shown is not changed, even with other line ends.
        QVERIFY(!dialog.changed());
        edit->setPlainText(QStringLiteral("new"));
        QVERIFY(dialog.changed());
        QCOMPARE(dialog.comment(), QStringLiteral("new"));
        dialog.reset();
        QCOMPARE(edit->toPlainText(), QStringLiteral("line one\nline two"));
    }

    // OK on an untouched comment changes nothing, whatever the editor
    // makes of its characters (no-break spaces, line separators).
    void untouchedIsUnchanged()
    {
        const QString text = QStringLiteral(u"a\u00a0b\u2028c\r\nd");
        app::CommentDialog dialog(QStringLiteral("a.zip"), text);
        QVERIFY(!dialog.changed());
        QVERIFY(dialog.comment().contains(QChar(0xA0))); // Kept when edited elsewhere.
        dialog.findChild<QPlainTextEdit *>(QStringLiteral("comment"))->appendPlainText(QStringLiteral("x"));
        QVERIFY(dialog.changed());
        QVERIFY(dialog.comment().contains(QChar(0xA0)));
    }

    // commentfromfile: the file's lines (shown with line feeds).
    void loadsFromAFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("c.txt"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("first\nsecond\n") == 13);
        file.close();
        app::CommentDialog dialog(QStringLiteral("a.zip"), QString());
        QVERIFY(dialog.load(path));
        QCOMPARE(dialog.comment(), QStringLiteral("first\nsecond"));
        QVERIFY(!dialog.load(dir.filePath(QStringLiteral("none"))));
    }

    void savesToAFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("out.txt"));
        app::CommentDialog dialog(QStringLiteral("a.zip"), QStringLiteral("saved\ntext"));
        QVERIFY(dialog.save(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("saved\ntext"));
    }

    void readOnly()
    {
        app::CommentDialog dialog(QStringLiteral("a.rar"), QStringLiteral("x"));
        dialog.setReadOnly(QStringLiteral("why"));
        QVERIFY(dialog.findChild<QPlainTextEdit *>(QStringLiteral("comment"))->isReadOnly());
    }
};

QTEST_MAIN(TestCommentDialog)
#include "tst_commentdialog.moc"
