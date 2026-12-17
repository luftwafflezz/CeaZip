// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: progress and report window for a running task
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "TaskDialog.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace ceazip::app {

TaskDialog::TaskDialog(const QString &title, launcher::TaskRunner *runner, QWidget *parent)
    : QDialog(parent)
    , m_runner(runner)
    , m_status(new QLabel(tr("Working..."), this))
    , m_progress(new QProgressBar(this))
    , m_log(new QPlainTextEdit(this))
{
    setWindowTitle(title);
    resize(640, 400);

    m_progress->setRange(0, 0); // busy until the first percentage arrives
    m_log->setReadOnly(true);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_log->setLineWrapMode(QPlainTextEdit::NoWrap);

    auto *buttons = new QDialogButtonBox(this);
    m_openButton = buttons->addButton(tr("Open output folder"), QDialogButtonBox::ActionRole);
    m_stopButton = buttons->addButton(tr("Stop"), QDialogButtonBox::RejectRole);
    m_closeButton = buttons->addButton(QDialogButtonBox::Close);
    m_openButton->hide();
    m_closeButton->setEnabled(false);

    auto *layout = new QVBoxLayout(this);
    m_status->setTextFormat(Qt::PlainText); // Messages may name files.
    layout->addWidget(m_status);
    layout->addWidget(m_progress);
    layout->addWidget(m_log, 1);
    layout->addWidget(buttons);

    connect(m_stopButton, &QPushButton::clicked, m_runner, &launcher::TaskRunner::stop);
    connect(m_closeButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_openButton, &QPushButton::clicked, this, [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_outputFolder));
    });
    connect(m_runner, &launcher::TaskRunner::progressChanged, this, &TaskDialog::onProgress);
    connect(m_runner, &launcher::TaskRunner::outputReceived, this, &TaskDialog::onOutput);
    connect(m_runner, &launcher::TaskRunner::finished, this, &TaskDialog::onFinished);
}

void TaskDialog::setOutputFolder(const QString &folder)
{
    m_outputFolder = folder;
}

void TaskDialog::reject()
{
    if (m_runner->isRunning()) {
        m_status->setText(tr("Stopping..."));
        m_runner->stop();
        return;
    }
    QDialog::reject();
}

void TaskDialog::onProgress(int percent)
{
    m_progress->setRange(0, 100);
    m_progress->setValue(percent);
}

void TaskDialog::onOutput(const QString &text)
{
    m_log->moveCursor(QTextCursor::End);
    m_log->insertPlainText(text);
    m_log->moveCursor(QTextCursor::End);
}

void TaskDialog::setCloseWhenSucceeded(bool close)
{
    m_closeWhenSucceeded = close;
}

void TaskDialog::onFinished(const launcher::TaskResult &result)
{
    if (m_closeWhenSucceeded && result.succeeded()) {
        accept();
        return;
    }
    if (m_progress->maximum() == 0)
        m_progress->setRange(0, 100);
    if (result.succeeded())
        m_progress->setValue(100);
    m_status->setText(result.message);
    if (!result.started)
        m_log->appendPlainText(result.message);
    m_stopButton->setEnabled(false);
    m_closeButton->setEnabled(true);
    m_closeButton->setDefault(true);
    m_closeButton->setFocus();
    if (!m_outputFolder.isEmpty() && result.started && !result.crashed)
        m_openButton->show();
}

} // namespace ceazip::app
