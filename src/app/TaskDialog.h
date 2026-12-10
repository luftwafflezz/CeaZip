// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: progress and report window for a running task
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// A first, small stand-in for PeaZip's task window (unitgwrap.lfm):
// progress bar, backend log, Stop, and the result when the task ends.

#pragma once

#include "launcher/TaskRunner.h"

#include <QDialog>

class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;

namespace ceazip::app {

class TaskDialog : public QDialog
{
    Q_OBJECT

public:
    TaskDialog(const QString &title, launcher::TaskRunner *runner, QWidget *parent = nullptr);

    // Folder to offer opening when the task succeeds (extraction output).
    void setOutputFolder(const QString &folder);
    // Close by itself when the task succeeds (a step toward something
    // else, as extracting a file to open it); a failure stays shown.
    void setCloseWhenSucceeded(bool close);

    // Escape and the window's close button end here. While the task runs
    // they stop it instead of hiding the dialog, so a task never goes on
    // unseen; the dialog closes once the task has ended.
    void reject() override;

private:
    void onProgress(int percent);
    void onOutput(const QString &text);
    void onFinished(const launcher::TaskResult &result);

    launcher::TaskRunner *m_runner;
    QLabel *m_status;
    QProgressBar *m_progress;
    QPlainTextEdit *m_log;
    QPushButton *m_stopButton;
    QPushButton *m_openButton;
    QPushButton *m_closeButton;
    QString m_outputFolder;
    bool m_closeWhenSucceeded = false;
};

} // namespace ceazip::app
