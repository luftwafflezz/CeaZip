// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: runs a backend program and reports its progress and result
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "launcher/TaskRunner.h"

#include "launcher/ExitCodes.h"
#include "launcher/ProgressParser.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QTimer>

namespace ceazip::launcher {

namespace {

constexpr int kKillDelayMs = 3000;
// Enough of the end of stderr to hold the latest 7-Zip progress update.
constexpr qsizetype kProgressTail = 512;

} // namespace

TaskRunner::TaskRunner(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_killTimer(new QTimer(this))
{
    m_killTimer->setSingleShot(true);
    m_killTimer->setInterval(kKillDelayMs);
    connect(m_killTimer, &QTimer::timeout, m_process, &QProcess::kill);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &TaskRunner::readStandardOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &TaskRunner::readStandardError);
    connect(m_process, &QProcess::finished, this, &TaskRunner::onFinished);
    connect(m_process, &QProcess::errorOccurred, this, &TaskRunner::onErrorOccurred);
}

TaskRunner::~TaskRunner()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(kKillDelayMs);
    }
}

bool TaskRunner::start(const QString &program, const QStringList &arguments,
                       const QByteArray &input)
{
    if (!m_finished)
        return false;
    m_finished = false;
    m_stopRequested = false;
    m_output.clear();
    m_errorOutput.clear();
    m_outDecoder.resetState();
    m_errDecoder.resetState();
    m_program = program;
    m_progress = -1;

    m_process->start(program, arguments, QIODevice::ReadWrite);
    if (!m_process->waitForStarted()) {
        // errorOccurred(FailedToStart) has already called finish().
        return !m_finished;
    }
    if (!input.isEmpty())
        m_process->write(input);
    m_process->closeWriteChannel();
    return true;
}

void TaskRunner::stop()
{
    if (m_process->state() == QProcess::NotRunning)
        return;
    m_stopRequested = true;
    m_process->terminate();
    // Counted from the first Stop: pressing it again does not put off the
    // kill.
    if (!m_killTimer->isActive())
        m_killTimer->start();
}

bool TaskRunner::isRunning() const
{
    return !m_finished;
}

void TaskRunner::readStandardOutput()
{
    const QString text = m_outDecoder.decode(m_process->readAllStandardOutput());
    if (text.isEmpty())
        return;
    m_output += text;
    emit outputReceived(text);
}

void TaskRunner::readStandardError()
{
    const QString text = m_errDecoder.decode(m_process->readAllStandardError());
    if (text.isEmpty())
        return;
    m_errorOutput += text;
    if (!m_sevenZipCodes) {
        emit outputReceived(text);
        return;
    }
    const int percent = parseSevenZipProgress(QStringView(m_errorOutput).right(kProgressTail));
    if (percent >= 0 && percent != m_progress) {
        m_progress = percent;
        emit progressChanged(percent);
    }
}

void TaskRunner::onFinished(int exitCode, QProcess::ExitStatus status)
{
    m_killTimer->stop();
    readStandardOutput();
    readStandardError();

    TaskResult result;
    result.started = true;
    result.exitCode = exitCode;
    result.crashed = (status == QProcess::CrashExit) && !m_stopRequested;
    result.stopped = m_stopRequested;
    result.warnings = m_sevenZipCodes && !result.crashed && exitCode == Warning;
    if (result.stopped) {
        result.message = stoppedMessage();
    } else if (result.crashed) {
        result.message = QCoreApplication::translate("ceazip::launcher::TaskRunner",
                                                     "%1 ended unexpectedly.")
                             .arg(m_program);
    } else if (exitCode == 0 && m_sevenZipCodes && m_nothingIsWarning
               && m_output.contains(QStringLiteral("\nNo files to process"))) {
        result.exitCode = Warning;
        result.warnings = true;
        result.message = QCoreApplication::translate("ceazip::launcher::TaskRunner",
                                                     "7-Zip found none of the items asked for: nothing was done.");
    } else if (exitCode == 0 || m_sevenZipCodes) {
        result.message = describeExitCode(exitCode);
    } else {
        // Other programs (zstd, brotli) have no warning code: any other
        // than 0 is a failure.
        result.message = QCoreApplication::translate("ceazip::launcher::TaskRunner",
                                                     "%1 failed (exit code %2).")
                             .arg(QFileInfo(m_program).fileName())
                             .arg(exitCode);
    }
    finish(result);
}

void TaskRunner::onErrorOccurred(QProcess::ProcessError error)
{
    if (error != QProcess::FailedToStart || m_finished)
        return;
    TaskResult result;
    result.started = false;
    result.exitCode = CannotExecute;
    result.message = describeExitCode(CannotExecute) + QStringLiteral(" (")
        + m_process->errorString() + QLatin1Char(')');
    finish(result);
}

void TaskRunner::finish(TaskResult result)
{
    if (m_finished)
        return;
    m_finished = true;
    result.output = m_output;
    result.errorOutput = m_errorOutput;
    if (result.succeeded() && m_progress != 100) {
        m_progress = 100;
        emit progressChanged(100);
    }
    emit finished(result);
}

} // namespace ceazip::launcher
