// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: main window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "MainWindow.h"

#include "ArchiveModel.h"
#include "FoldersFirstProxy.h"
#include "TaskDialog.h"

#include "core/AppInfo.h"
#include "core/PathUtils.h"
#include "core/StringUtils.h"
#include "core/backends/SevenZipCommand.h"
#include "core/backends/SevenZipListParser.h"
#include "core/Settings.h"
#include "core/FileTypes.h"
#include "core/LanguageFile.h"
#include "core/backends/SevenZipLocator.h"
#include "launcher/TaskRunner.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSortFilterProxyModel>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeView>

namespace ceazip::app {

QStringList openArchiveFilters()
{
    const QString patterns = core::archiveNameFilters().join(QLatin1Char(' '));
    return {MainWindow::tr("Archives (%1)").arg(patterns), MainWindow::tr("All files (*)")};
}

MainWindow::MainWindow(core::Settings &settings, QWidget *parent)
    : QMainWindow(parent)
    , m_settings(settings)
    , m_model(new ArchiveModel(this))
    , m_proxy(new FoldersFirstProxy(this))
    , m_view(new QTreeView(this))
    , m_lister(new launcher::TaskRunner(this))
{
    setWindowTitle(core::applicationName());
    resize(960, 600);

    m_proxy->setSourceModel(m_model);
    m_proxy->setSortRole(ArchiveModel::SortRole);

    m_view->setModel(m_proxy);
    m_view->setRootIsDecorated(false);
    m_view->setUniformRowHeights(true);
    m_view->setAlternatingRowColors(true);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSortingEnabled(true);
    m_view->sortByColumn(ArchiveModel::NameColumn, Qt::AscendingOrder);
    m_view->header()->setStretchLastSection(false);
    m_view->header()->setSectionResizeMode(ArchiveModel::NameColumn, QHeaderView::Stretch);
    setCentralWidget(m_view);

    connect(m_lister, &launcher::TaskRunner::finished, this, &MainWindow::onListed);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &MainWindow::updateActions);

    createActions();
    createMenus();
    createToolBar();
    updateActions();
    statusBar()->showMessage(tr("Open an archive to see its contents."));
}

void MainWindow::openArchive(const QString &path)
{
    if (m_lister->isRunning()) {
        statusBar()->showMessage(tr("Still opening %1.").arg(QFileInfo(m_pendingPath).fileName()));
        return;
    }
    clearArchive();
    m_pendingPath = QFileInfo(path).absoluteFilePath();
    m_pendingPassword.clear();
    startListing();
}

void MainWindow::startListing()
{
    m_sevenZip = sevenZipProgram();
    if (m_sevenZip.isEmpty()) {
        m_pendingPath.clear();
        updateActions();
        return;
    }
    statusBar()->showMessage(tr("Opening %1...").arg(QFileInfo(m_pendingPath).fileName()));
    m_lister->start(m_sevenZip, core::sevenZipListArguments(m_pendingPath),
                    core::sevenZipPasswordInput(m_pendingPassword));
    updateActions();
}

void MainWindow::onListed(const launcher::TaskResult &result)
{
    const QString name = QFileInfo(m_pendingPath).fileName();
    const core::ArchiveListing listing =
        core::sevenZipListingFromRun(result.output, result.errorOutput);

    if (listing.needsPassword) {
        const QString prompt = m_pendingPassword.isEmpty()
            ? tr("%1 is encrypted. Enter its password:").arg(name)
            : tr("Wrong password for %1. Enter its password:").arg(name);
        if (askPassword(prompt, &m_pendingPassword)) {
            startListing();
            return;
        }
        m_pendingPath.clear();
        statusBar()->showMessage(tr("Opening %1 cancelled.").arg(name));
        updateActions();
        return;
    }

    if (!listing.valid) {
        const QString details =
            listing.errors.isEmpty() ? result.message : listing.errors.join(QLatin1Char('\n'));
        m_pendingPath.clear();
        statusBar()->showMessage(tr("Could not open %1.").arg(name));
        updateActions();
        QMessageBox::warning(this, tr("Cannot open archive"),
                             tr("%1 could not be opened.").arg(name) + QStringLiteral("\n\n")
                                 + details);
        return;
    }

    m_archivePath = m_pendingPath;
    m_password = m_pendingPassword;
    m_pendingPath.clear();
    m_model->setListing(listing);
    m_model->showFlat();
    setWindowTitle(QStringLiteral("%1 - %2").arg(name, core::applicationName()));

    QString status = tr("%1: %2 files, %3 folders, %4")
                         .arg(listing.type.isEmpty() ? name : listing.type)
                         .arg(listing.fileCount)
                         .arg(listing.folderCount)
                         .arg(core::niceNumber(listing.totalSize));
    if (listing.encrypted)
        status += tr(", encrypted");
    const QStringList problems = listing.errors + listing.warnings;
    if (!problems.isEmpty())
        status += QStringLiteral(" (") + problems.join(QStringLiteral("; ")) + QLatin1Char(')');
    statusBar()->showMessage(status);
    updateActions();
}

void MainWindow::clearArchive()
{
    m_model->clear();
    m_archivePath.clear();
    m_password.clear();
    setWindowTitle(core::applicationName());
    updateActions();
}

void MainWindow::testArchive()
{
    if (m_archivePath.isEmpty() || !ensureContentsPassword())
        return;
    runTask(tr("Testing %1").arg(QFileInfo(m_archivePath).fileName()),
            core::sevenZipTestArguments(m_archivePath), QString());
}

void MainWindow::extractArchive(const QString &parentFolder, bool selectedOnly)
{
    if (m_archivePath.isEmpty())
        return;
    core::SevenZipExtractOptions options;
    options.overwrite = m_settings.overwritePolicy();
    if (selectedOnly) {
        options.items = selectedPaths();
        if (options.items.isEmpty()) {
            statusBar()->showMessage(tr("Select the items to extract first."));
            return;
        }
    }
    if (!ensureContentsPassword())
        return;
    options.outputDirectory =
        QDir(parentFolder).filePath(core::extractionFolderName(m_archivePath));
    runTask(tr("Extracting %1").arg(QFileInfo(m_archivePath).fileName()),
            core::sevenZipExtractArguments(m_archivePath, options), options.outputDirectory);
}

QString MainWindow::archivePath() const
{
    return m_archivePath;
}

bool MainWindow::askPassword(const QString &prompt, QString *password)
{
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Password"), prompt, QLineEdit::Password,
                                               QString(), &ok);
    if (!ok)
        return false;
    *password = text;
    return true;
}

bool MainWindow::ensureContentsPassword()
{
    if (!m_model->listing().encrypted || !m_password.isEmpty())
        return true;
    return askPassword(
        tr("%1 has encrypted contents. Enter its password:").arg(QFileInfo(m_archivePath).fileName()),
        &m_password);
}

QString MainWindow::sevenZipProgram()
{
    const QString program = core::findSevenZip(QCoreApplication::applicationDirPath());
    if (program.isEmpty()) {
        QMessageBox::warning(
            this, tr("7-Zip not found"),
            tr("CeaZip uses 7-Zip to read archives, and it was not found.\n\n"
               "Install your distribution's 7-Zip package (\"7zip\" or \"p7zip\"), or set "
               "the CEAZIP_7Z environment variable to the 7z program."));
    }
    return program;
}

void MainWindow::runTask(const QString &title, const QStringList &arguments,
                         const QString &outputFolder)
{
    const QString program = sevenZipProgram();
    if (program.isEmpty())
        return;
    auto *runner = new launcher::TaskRunner;
    auto *dialog = new TaskDialog(title, runner, this);
    runner->setParent(dialog);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setOutputFolder(outputFolder);
    dialog->open();
    runner->start(program, arguments, core::sevenZipPasswordInput(m_password));
}

QStringList MainWindow::selectedPaths() const
{
    QStringList paths;
    const QModelIndexList rows = m_view->selectionModel()->selectedRows();
    for (const QModelIndex &row : rows)
        paths << row.data(ArchiveModel::PathRole).toString();
    return paths;
}

void MainWindow::chooseArchive()
{
    const QString start =
        m_archivePath.isEmpty() ? QDir::homePath() : QFileInfo(m_archivePath).absolutePath();
    // The archive filter lists some 240 patterns; show only its name.
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open archive"), start, openArchiveFilters().join(QStringLiteral(";;")), nullptr,
        QFileDialog::HideNameFilterDetails);
    if (!path.isEmpty())
        openArchive(path);
}

void MainWindow::chooseExtractFolder(bool selectedOnly)
{
    if (m_archivePath.isEmpty())
        return;
    const QString folder = QFileDialog::getExistingDirectory(
        this, tr("Extract to"), QFileInfo(m_archivePath).absolutePath());
    if (!folder.isEmpty())
        extractArchive(folder, selectedOnly);
}

void MainWindow::createActions()
{
    m_openAction = new QAction(QIcon::fromTheme(QStringLiteral("document-open")),
                               tr("&Open archive..."), this);
    m_openAction->setShortcut(QKeySequence::Open);
    connect(m_openAction, &QAction::triggered, this, &MainWindow::chooseArchive);

    m_testAction = new QAction(QIcon::fromTheme(QStringLiteral("dialog-ok-apply")), tr("&Test"),
                               this);
    m_testAction->setShortcut(QKeySequence(tr("Ctrl+T")));
    connect(m_testAction, &QAction::triggered, this, &MainWindow::testArchive);

    m_extractAction = new QAction(QIcon::fromTheme(QStringLiteral("archive-extract")),
                                  tr("&Extract..."), this);
    m_extractAction->setShortcut(QKeySequence(tr("Ctrl+E")));
    connect(m_extractAction, &QAction::triggered, this, [this]() { chooseExtractFolder(false); });

    m_extractSelectedAction = new QAction(tr("Extract &selected..."), this);
    m_extractSelectedAction->setShortcut(QKeySequence(tr("Ctrl+Shift+E")));
    connect(m_extractSelectedAction, &QAction::triggered, this,
            [this]() { chooseExtractFolder(true); });
}

void MainWindow::createMenus()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_openAction);
    fileMenu->addSeparator();
    QAction *quitAction = fileMenu->addAction(tr("&Quit"), qApp, &QApplication::quit);
    quitAction->setShortcut(QKeySequence::Quit);
    quitAction->setMenuRole(QAction::QuitRole);

    QMenu *archiveMenu = menuBar()->addMenu(tr("&Archive"));
    archiveMenu->addAction(m_testAction);
    archiveMenu->addAction(m_extractAction);
    archiveMenu->addAction(m_extractSelectedAction);

    QMenu *optionsMenu = menuBar()->addMenu(tr("&Options"));
    createLanguageMenu(optionsMenu->addMenu(tr("&Language")));

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction *aboutAction = helpMenu->addAction(tr("&About CeaZip"), this, &MainWindow::showAbout);
    aboutAction->setMenuRole(QAction::AboutRole);
    QAction *aboutQtAction = helpMenu->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
    aboutQtAction->setMenuRole(QAction::AboutQtRole);
}

void MainWindow::createLanguageMenu(QMenu *menu)
{
    menu->setObjectName(QStringLiteral("languageMenu"));
    auto *group = new QActionGroup(menu);
    const QString current = m_settings.languageFile();

    auto addLanguage = [&](const QString &label, const QString &fileName) {
        QAction *action = menu->addAction(label);
        action->setCheckable(true);
        action->setChecked(fileName == current);
        action->setActionGroup(group);
        connect(action, &QAction::triggered, this, [this, fileName]() {
            m_settings.setLanguageFile(fileName);
            m_settings.sync();
            statusBar()->showMessage(tr("The language changes when CeaZip is restarted."));
        });
    };

    // default.txt is PeaZip's English, which CeaZip has built in.
    addLanguage(tr("English (built in)"), QStringLiteral("default.txt"));
    menu->addSeparator();
    const QList<core::LanguageFileInfo> files = core::findLanguageFiles(core::languageFolders());
    for (const core::LanguageFileInfo &file : files) {
        if (file.fileName != QStringLiteral("default.txt"))
            addLanguage(file.languageName, file.fileName);
    }
}

void MainWindow::createToolBar()
{
    QToolBar *toolBar = addToolBar(tr("Archive"));
    toolBar->setObjectName(QStringLiteral("archiveToolBar"));
    toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolBar->addAction(m_openAction);
    toolBar->addAction(m_extractAction);
    toolBar->addAction(m_testAction);
}

void MainWindow::updateActions()
{
    const bool busy = m_lister->isRunning();
    const bool open = !m_archivePath.isEmpty() && !busy;
    m_openAction->setEnabled(!busy);
    m_testAction->setEnabled(open);
    m_extractAction->setEnabled(open);
    m_extractSelectedAction->setEnabled(open && m_view->selectionModel()->hasSelection());
}

void MainWindow::showAbout()
{
    const QString text =
        tr("<h3>CeaZip %1</h3>"
           "<p>An archive manager written in C++ with Qt.</p>"
           "<p>%2</p>"
           "<p>CeaZip is free software: you can redistribute it and/or modify it under "
           "the terms of the GNU Lesser General Public License, version 3 or (at your "
           "option) any later version. It comes with ABSOLUTELY NO WARRANTY.</p>"
           "<p><a href=\"%3\">%3</a></p>")
            .arg(core::versionString(), core::peazipCredit().toHtmlEscaped(), core::homepageUrl());
    QMessageBox::about(this, tr("About CeaZip"), text);
}

} // namespace ceazip::app
