// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: runs a backend program and reports its progress and result
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// Takes over the job of PeaZip's task runner (PeaLauncher, unitgwrap.pas):
// start a backend, feed it input, collect its output, follow its progress
// and explain its exit code. The process handling itself is new code built
// on QProcess.

#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringDecoder>
#include <QStringList>

class QTimer;

namespace ceazip::launcher {

struct TaskResult
{
    int exitCode = -1;
    bool started = false; // false: the program could not be started.
    bool crashed = false;
    bool stopped = false; // stop() was called.
    QString message;      // What happened, for the user.
    QString output;       // Standard output.
    QString errorOutput;  // Standard error (7-Zip progress, or errors).

    bool warnings = false; // Done, with warnings (7-Zip's and zpaq's 1).

    bool succeeded() const { return started && !crashed && !stopped && exitCode == 0; }
    // Ran to its end, perhaps with warnings: what it wrote is kept.
    bool completed() const { return succeeded() || (started && !crashed && !stopped && warnings); }
};

class TaskRunner : public QObject
{
    Q_OBJECT

public:
    explicit TaskRunner(QObject *parent = nullptr);
    ~TaskRunner() override;

    // Whether the program is 7-Zip (the default): its exit code 1 is a
    // warning, and its standard error carries progress. Otherwise (zstd,
    // brotli) any code other than 0 is a failure, and standard error
    // carries messages, shown as output.
    void setSevenZipExitCodes(bool sevenZip) { m_sevenZipCodes = sevenZip; }
    // 7-Zip's "No files to process" (none of the items asked for is in
    // the archive) a warning, not a success: for a selection.
    void setNothingProcessedIsAWarning(bool warning) { m_nothingIsWarning = warning; }

    // Starts program with arguments, writes input to its standard input
    // and closes it. Only one task runs at a time; starting while running
    // does nothing and returns false.

    bool start(const QString &program, const QStringList &arguments,
               const QByteArray &input = QByteArray());

    // Asks the running task to stop (SIGTERM), then kills it if it has not
    // ended a few seconds later.
    void stop();

    bool isRunning() const;
    int progress() const { return m_progress; }

signals:
    void progressChanged(int percent);
    void outputReceived(const QString &text);
    void finished(const ceazip::launcher::TaskResult &result);

private:
    void readStandardOutput();
    void readStandardError();
    void onFinished(int exitCode, QProcess::ExitStatus status);
    void onErrorOccurred(QProcess::ProcessError error);
    void finish(TaskResult result);

    QProcess *m_process = nullptr;
    QTimer *m_killTimer = nullptr;
    QStringDecoder m_outDecoder{QStringDecoder::Utf8};
    QStringDecoder m_errDecoder{QStringDecoder::Utf8};
    QString m_output;
    QString m_errorOutput;
    QString m_program;
    bool m_sevenZipCodes = true;
    bool m_nothingIsWarning = false;
    int m_progress = -1;
    bool m_stopRequested = false;
    bool m_finished = true;
};

} // namespace ceazip::launcher
