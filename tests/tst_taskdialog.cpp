// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/TaskDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/TaskDialog.h"

#include <QSignalSpy>
#include <QTest>

using namespace ceazip;

namespace {

const QString kShell = QStringLiteral("/bin/sh");

} // namespace

class TestTaskDialog : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { qRegisterMetaType<launcher::TaskResult>(); }

    void closingWhileRunningStopsTheTaskAndStaysOpen()
    {
        launcher::TaskRunner runner;
        app::TaskDialog dialog(QStringLiteral("Test"), &runner);
        QSignalSpy finished(&runner, &launcher::TaskRunner::finished);
        QVERIFY(runner.start(kShell, {QStringLiteral("-c"), QStringLiteral("sleep 30")}));
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));

        QTest::keyClick(&dialog, Qt::Key_Escape);
        QVERIFY(dialog.isVisible());

        // Closing asked the task to stop; the dialog shows how it ended.
        QVERIFY(finished.wait(10000));
        QVERIFY(finished.first().at(0).value<launcher::TaskResult>().stopped);
        QVERIFY(dialog.isVisible());

        // Once the task has ended, the dialog closes normally.
        QTest::keyClick(&dialog, Qt::Key_Escape);
        QVERIFY(!dialog.isVisible());
    }

    void windowCloseWhileRunningStaysOpen()
    {
        launcher::TaskRunner runner;
        app::TaskDialog dialog(QStringLiteral("Test"), &runner);
        QSignalSpy finished(&runner, &launcher::TaskRunner::finished);
        QVERIFY(runner.start(kShell, {QStringLiteral("-c"), QStringLiteral("sleep 30")}));
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));

        QVERIFY(!dialog.close());
        QVERIFY(dialog.isVisible());
        QVERIFY(finished.wait(10000));
        QVERIFY(dialog.close());
    }

    void closesNormallyAfterTheTask()
    {
        launcher::TaskRunner runner;
        app::TaskDialog dialog(QStringLiteral("Test"), &runner);
        QSignalSpy finished(&runner, &launcher::TaskRunner::finished);
        QVERIFY(runner.start(kShell, {QStringLiteral("-c"), QStringLiteral("exit 0")}));
        QVERIFY(finished.wait(10000));
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QTest::keyClick(&dialog, Qt::Key_Escape);
        QVERIFY(!dialog.isVisible());
    }
};

QTEST_MAIN(TestTaskDialog)
#include "tst_taskdialog.moc"
