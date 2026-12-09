// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for launcher/ExitCodes
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "launcher/ExitCodes.h"

#include <QTest>

using namespace ceazip::launcher;

class TestExitCodes : public QObject
{
    Q_OBJECT

private slots:
    void knownCodes_data()
    {
        QTest::addColumn<int>("code");
        QTest::addColumn<QString>("expected");
        QTest::newRow("success") << 0 << "Task successfully completed";
        QTest::newRow("warning")
            << 1 << "1: Warning, non fatal error(s); i.e. some files missing or locked";
        QTest::newRow("fatal") << 2 << "2: Fatal error occurred";
        QTest::newRow("command line") << 7 << "7: Error, got incorrect command line";
        QTest::newRow("memory") << 8 << "8: Error, not enough memory for requested operation";
        QTest::newRow("cannot execute") << 127 << "127: Cannot execute requested operation";
        QTest::newRow("stopped") << 255 << "255: Task halted by the user";
    }

    void knownCodes()
    {
        QFETCH(int, code);
        QFETCH(QString, expected);
        QCOMPARE(describeExitCode(code), expected);
    }

    void unknownCode()
    {
        QCOMPARE(describeExitCode(42), QStringLiteral("42: Unknown error encountered"));
    }

    void stopped()
    {
        QVERIFY(stoppedMessage().startsWith(QStringLiteral("Task halted by the user")));
    }
};

QTEST_GUILESS_MAIN(TestExitCodes)
#include "tst_exitcodes.moc"
