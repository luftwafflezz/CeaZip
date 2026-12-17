// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for launcher/TaskRunner, using /bin/sh as the backend
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "launcher/ExitCodes.h"
#include "launcher/TaskRunner.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>

using namespace ceazip::launcher;

namespace {

const QString kShell = QStringLiteral("/bin/sh");

QStringList script(const QString &body)
{
    return {QStringLiteral("-c"), body};
}

TaskResult waitForResult(QSignalSpy &spy)
{
    if (spy.isEmpty() && !spy.wait(10000))
        qFatal("task did not finish");
    return spy.takeFirst().at(0).value<TaskResult>();
}

} // namespace

class TestTaskRunner : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { qRegisterMetaType<TaskResult>(); }

    void success()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QSignalSpy progress(&runner, &TaskRunner::progressChanged);
        QVERIFY(runner.start(kShell, script(QStringLiteral("echo out; echo err >&2"))));
        const TaskResult result = waitForResult(finished);
        QVERIFY(result.started);
        QVERIFY(result.succeeded());
        QCOMPARE(result.exitCode, 0);
        QCOMPARE(result.output, QStringLiteral("out\n"));
        QCOMPARE(result.errorOutput, QStringLiteral("err\n"));
        QCOMPARE(result.message, describeExitCode(0));
        // A successful task always ends at 100%.
        QVERIFY(!progress.isEmpty());
        QCOMPARE(progress.last().at(0).toInt(), 100);
        QVERIFY(!runner.isRunning());
    }

    void failureExitCode()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("exit 2"))));
        const TaskResult result = waitForResult(finished);
        QVERIFY(!result.succeeded());
        QCOMPARE(result.exitCode, 2);
        QCOMPARE(result.message, describeExitCode(2));
    }

    void otherProgramsCodes()
    {
        // Not 7-Zip: 1 is a failure, not a warning.
        TaskRunner runner;
        runner.setSevenZipExitCodes(false);
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("exit 1"))));
        const TaskResult result = waitForResult(finished);
        QVERIFY(!result.succeeded());
        QCOMPARE(result.message, QStringLiteral("sh failed (exit code 1)."));
    }

    void missingProgram()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(!runner.start(QStringLiteral("/nonexistent/ceazip-no-such-7z"), {}));
        const TaskResult result = waitForResult(finished);
        QVERIFY(!result.started);
        QCOMPARE(result.exitCode, int(CannotExecute));
        QVERIFY(result.message.startsWith(describeExitCode(CannotExecute)));
        QVERIFY(!runner.isRunning());
    }

    void inputGoesToStdin()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("read pw; echo \"got $pw\"")),
                             QByteArray("secret\n")));
        QCOMPARE(waitForResult(finished).output, QStringLiteral("got secret\n"));
    }

    void stdinIsClosed()
    {
        // A backend that reads standard input (7z asking for a password)
        // sees end of input instead of waiting forever.
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("cat; echo done"))));
        QVERIFY(finished.wait(5000));
        QCOMPARE(finished.takeFirst().at(0).value<TaskResult>().output, QStringLiteral("done\n"));
    }

    void progressFromStderr()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QSignalSpy progress(&runner, &TaskRunner::progressChanged);
        QVERIFY(runner.start(
            kShell, script(QStringLiteral("printf ' 42%%' >&2; sleep 0.3; printf '\\b\\b\\b\\b 77%%' >&2; "
                                          "sleep 0.3; exit 1"))));
        const TaskResult result = waitForResult(finished);
        QCOMPARE(result.exitCode, 1);
        QList<int> values;
        for (const QList<QVariant> &args : progress)
            values << args.at(0).toInt();
        QCOMPARE(values, (QList<int>{42, 77}));
    }

    void outputSignal()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QSignalSpy output(&runner, &TaskRunner::outputReceived);
        QVERIFY(runner.start(kShell, script(QStringLiteral("printf 'é'"))));
        waitForResult(finished);
        QString all;
        for (const QList<QVariant> &args : output)
            all += args.at(0).toString();
        QCOMPARE(all, QStringLiteral("é"));
    }

    void onlyOneTaskAtATime()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("sleep 0.5"))));
        QVERIFY(runner.isRunning());
        QVERIFY(!runner.start(kShell, script(QStringLiteral("true"))));
        waitForResult(finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("true"))));
        QVERIFY(waitForResult(finished).succeeded());
    }

    // 7-Zip's 1 (and zpaq's): done, with warnings; what was written stays.
    void warningsComplete()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("exit 1"))));
        TaskResult result = waitForResult(finished);
        QVERIFY(!result.succeeded());
        QVERIFY(result.completed());
        QVERIFY(runner.start(kShell, script(QStringLiteral("exit 2"))));
        QVERIFY(!waitForResult(finished).completed());
        runner.setSevenZipExitCodes(false);
        QVERIFY(runner.start(kShell, script(QStringLiteral("exit 1"))));
        QVERIFY(!waitForResult(finished).completed());
    }

    // Review finding: 7-Zip says "No files to process" and 0 when none of
    // the items asked for is in the archive: nothing written, "done".
    void nothingProcessedIsAWarning()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        const QStringList nothing = script(QStringLiteral("printf 'x\\n\\nNo files to process\\nEverything is Ok\\n'"));
        QVERIFY(runner.start(kShell, nothing));
        QVERIFY(waitForResult(finished).succeeded()); // Not asked for.
        runner.setNothingProcessedIsAWarning(true);
        QVERIFY(runner.start(kShell, nothing));
        const TaskResult result = waitForResult(finished);
        QVERIFY(!result.succeeded());
        QVERIFY(result.warnings);
        QVERIFY2(result.message.contains(QStringLiteral("none")), qPrintable(result.message));
    }

    // Review finding: each Stop restarted the wait before killing, so a
    // program deaf to SIGTERM ran on while Stop was pressed again.
    void stopAgainStillKills()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("trap '' TERM; while :; do sleep 0.1; done"))));
        QTest::qWait(200);
        QElapsedTimer clock;
        clock.start();
        runner.stop();
        while (finished.isEmpty() && clock.elapsed() < 10000) {
            QTest::qWait(1000);
            runner.stop();
        }
        QVERIFY(!finished.isEmpty());
        QVERIFY2(clock.elapsed() < 5000, qPrintable(QString::number(clock.elapsed())));
        QVERIFY(waitForResult(finished).stopped);
    }

    void stop()
    {
        TaskRunner runner;
        QSignalSpy finished(&runner, &TaskRunner::finished);
        QVERIFY(runner.start(kShell, script(QStringLiteral("sleep 30"))));
        runner.stop();
        const TaskResult result = waitForResult(finished);
        QVERIFY(result.stopped);
        QVERIFY(!result.crashed);
        QVERIFY(!result.succeeded());
        QCOMPARE(result.message, stoppedMessage());
    }
};

QTEST_GUILESS_MAIN(TestTaskRunner)
#include "tst_taskrunner.moc"
