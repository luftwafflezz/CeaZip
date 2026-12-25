// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: main window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "MainWindow.h"

#include "ArchiveModel.h"
#include "CreateArchiveDialog.h"
#include "FoldersFirstProxy.h"
#include "CommentDialog.h"
#include "SettingsDialog.h"
#include "TextSafety.h"
#include "KeyToolsDialog.h"
#include "PathsDialog.h"
#include "ReportDialog.h"
#include "Theme.h"
#include "FiltersDialog.h"
#include "PasswordDialog.h"
#include "PasswordManagerDialog.h"
#include "InputDialog.h"
#include "ImageCropDialog.h"
#include "ImageResizeDialog.h"
#include "ImageTools.h"
#include "ImageViewer.h"
#include "SecureDeleteDialog.h"
#include "SelectDialog.h"
#include "WebSearchDialog.h"
#include "SplitFileDialog.h"
#include "TaskDialog.h"

#include "core/PathList.h"
#include "core/AppInfo.h"
#include "core/NameEdits.h"
#include "core/ArchiveTree.h"
#include "core/FileTypes.h"
#include "core/LanguageFile.h"
#include "core/PathUtils.h"
#include "core/ProcessScan.h"
#include "core/Settings.h"
#include "core/StringUtils.h"
#include "core/backends/SevenZipCommand.h"
#include "core/backends/SevenZipListParser.h"
#include "core/backends/SevenZipLocator.h"
#include "core/backends/AceCommand.h"
#include "pea/PeaReader.h"
#include "core/backends/PeaCommand.h"
#include "core/backends/ZpaqCommand.h"
#include "core/FolderMerge.h"
#include "launcher/TaskRunner.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEventLoop>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QProgressDialog>
#include <QScopeGuard>
#include <QImageReader>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QLabel>
#include <QUtf8StringView>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QCloseEvent>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QLockFile>
#include <QDateTime>
#include <QDirIterator>
#include <QHash>
#include <QPointer>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolBar>
#include <QTreeView>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <iterator>
#include <cerrno>
#include <cstring>
#include <sys/stat.h>

namespace ceazip::app {

namespace {

// In a folder of files opened from archives: each file as it was
// extracted, a line each: its modification time (ms), its size, and its
// path in the folder, percent-encoded.
const QString kManifest = QStringLiteral(".manifest");
// In a folder of files opened from archives left by a crash, once the user
// chose to keep it: not asked about again.
const QString kKeptMarker = QStringLiteral(".kept");

// A folder of files opened from archives left by a CeaZip from before
// locks and manifests (neither in it).
bool fromOlderVersion(const QString &folder)
{
    return !QFileInfo::exists(folder + QStringLiteral("/.lock"))
        && !QFileInfo::exists(folder + QLatin1Char('/') + kManifest);
}

// Those of such folders that may be in use, untold: by that older CeaZip,
// still running (any CeaZip of this user but this one, then), or by a
// program with a file in one open, working in it or run from it (or a
// library). All at once: each look reads all of /proc.
QSet<QString> olderFoldersInUse(const QStringList &folders)
{
    if (folders.isEmpty())
        return {};
    if (core::otherProcessNamed(QStringLiteral("ceazip")))
        return QSet<QString>(folders.cbegin(), folders.cend());
    const QHash<QString, QList<qint64>> users = core::pidsUsing(folders);
    return QSet<QString>(users.keyBegin(), users.keyEnd());
}

// Names editors give their backups: "a.txt~", "a.txt.bak", "a.txt.orig",
// "#a.txt#".
bool isBackupName(const QString &name)
{
    return name.endsWith(QLatin1Char('~')) || name.endsWith(QStringLiteral(".bak"))
           || name.endsWith(QStringLiteral(".orig"))
           || (name.size() > 1 && name.startsWith(QLatin1Char('#')) && name.endsWith(QLatin1Char('#')));
}

// Files under root, a folder of files opened from archives, changed since
// its manifest recorded them, or saved there since: not hidden ones or
// those in hidden folders made there (editors' swap and lock files, a
// ".git"; hidden folders CeaZip extracted, ".config/" from a zpaq archive,
// count as any), nor editors' backups. Each file is opened from a folder
// of its own ("1", "2"...), recorded before it is shown: one with nothing
// recorded is an opening that did not finish (a crash), never shown, as is
// all of a root without a manifest.
QStringList changedOpenedFiles(const QString &root)
{
    QHash<QString, std::pair<qint64, qint64>> recorded;
    QSet<QString> shown; // Folders of files opened.
    QSet<QString> extracted; // Folders holding files recorded.
    QFile manifest(QDir(root).filePath(kManifest));
    if (!manifest.open(QIODevice::ReadOnly))
        return {};
    for (const QByteArray &line : manifest.readAll().split('\n')) {
        const QList<QByteArray> fields = line.split(' ');
        if (fields.size() != 3)
            continue;
        const QString path = QString::fromUtf8(QByteArray::fromPercentEncoding(fields.at(2)));
        recorded.insert(path, {fields.at(0).toLongLong(), fields.at(1).toLongLong()});
        shown.insert(path.section(QLatin1Char('/'), 0, 0));
        for (qsizetype at = path.lastIndexOf(QLatin1Char('/')); at > 0; at = path.lastIndexOf(QLatin1Char('/'), at - 1)) {
            const QString folder = path.left(at);
            if (extracted.contains(folder))
                break; // And those above.
            extracted.insert(folder);
        }
    }
    QStringList changed;
    QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo info = it.fileInfo();
        const QString relative = path.mid(root.size() + 1);
        const auto found = recorded.constFind(relative);
        if (found != recorded.cend()) {
            if (found->first != info.lastModified().toMSecsSinceEpoch() || found->second != info.size())
                changed << path;
            continue;
        }
        const QStringList names = relative.split(QLatin1Char('/'));
        bool digits = names.size() > 1;
        for (const QChar c : names.first())
            digits = digits && c.isDigit();
        if (digits && !shown.contains(names.first()))
            continue; // Not opened yet.
        bool hidden = names.last().startsWith(QLatin1Char('.'));
        QString above;
        for (qsizetype n = 0; !hidden && n + 1 < names.size(); ++n) {
            above += (n > 0 ? QStringLiteral("/") : QString()) + names.at(n);
            hidden = names.at(n).startsWith(QLatin1Char('.')) && !extracted.contains(above);
        }
        if (hidden || isBackupName(names.last()))
            continue;
        changed << path;
    }
    return changed;
}

// Records files under root as they are now (see changedOpenedFiles()).
// False if the manifest could not be written.
bool recordOpenedFiles(const QString &root, const QStringList &files)
{
    QByteArray lines;
    for (const QString &path : files) {
        const QFileInfo info(path);
        lines += QByteArray::number(info.lastModified().toMSecsSinceEpoch()) + ' ' + QByteArray::number(info.size())
                 + ' ' + path.mid(root.size() + 1).toUtf8().toPercentEncoding() + '\n';
    }
    QFile manifest(QDir(root).filePath(kManifest));
    if (!manifest.open(QIODevice::WriteOnly | QIODevice::Append))
        return false;
    const bool written = manifest.write(lines) == lines.size();
    return written && manifest.flush();
}

// ceazip-pea's arguments, as PeaZip's compose_unpea_cl, but the password
// goes over standard input (peaPasswordInput), not the command line.
QStringList peaArguments(const QString &archive, const QString &output, const QString &mode,
                         const core::Secret &secret)
{
    return {QStringLiteral("UNPEA"), archive, output, QStringLiteral("RESETDATE"), QStringLiteral("RESETATTR"),
            mode, QStringLiteral("STDIN"), secret.keyfile.isEmpty() ? QStringLiteral("NOKEYFILE") : secret.keyfile};
}

QByteArray peaPasswordInput(const QString &password)
{
    return password.toUtf8() + '\n';
}

// A PEA archive's listing, read by CeaZip; stop stops it.
core::ArchiveListing peaListing(const QString &archive, const core::Secret &secret,
                                const std::shared_ptr<std::atomic<bool>> &stop)
{
    pea::PeaOptions options;
    options.password = secret.peaPassword().toUtf8();
    options.keyfile = secret.keyfile;
    options.progress = [stop](qint64, qint64) { return !stop->load(); };
    const pea::PeaResult result = pea::readPea(archive, options);
    options.password.fill(0);
    core::ArchiveListing listing;
    listing.type = QStringLiteral("PEA");
    listing.encrypted = result.info.encrypted;
    // Names are encrypted too: nothing is listed without the password.
    listing.needsPassword = result.passwordNeeded || result.wrongPassword;
    listing.valid = result.error.isEmpty();
    if (!result.error.isEmpty())
        listing.errors << result.error;
    for (const pea::PeaEntry &item : result.entries) {
        core::ArchiveEntry entry;
        entry.path = item.path;
        entry.name = QFileInfo(item.path).fileName();
        entry.isFolder = item.folder;
        if (!item.folder) {
            const QString suffix = QFileInfo(entry.name).suffix();
            entry.extension = suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix;
            entry.size = quint64(item.size);
            listing.totalSize += quint64(item.size);
            ++listing.fileCount;
        } else {
            ++listing.folderCount;
        }
        if (item.modified.isValid())
            entry.modified = item.modified.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"));
        listing.entries << entry;
    }
    return listing;
}

} // namespace

QStringList openArchiveFilters()
{
    const QString patterns = core::archiveNameFilters().join(QLatin1Char(' '));
    return {MainWindow::tr("Archives (%1)").arg(patterns), MainWindow::tr("All files (*)")};
}

MainWindow::MainWindow(core::Settings &settings, QWidget *parent, Purpose purpose)
    : QMainWindow(parent)
    , m_settings(settings)
    , m_purpose(purpose)
    , m_diskModel(new QFileSystemModel(this))
    , m_model(new ArchiveModel(this))
    , m_proxy(new FoldersFirstProxy(this))
    , m_view(new QTreeView(this))
    , m_address(new QLineEdit(this))
    , m_watcher(new QFileSystemWatcher(this))
    , m_treeModel(new QFileSystemModel(this))
    , m_tree(new QTreeView(this))
    , m_sideSelector(new QComboBox(this))
    , m_history(core::diskLocation(QDir::homePath()))
{
    // Folders of files opened from archives, left by a CeaZip that ended
    // without removing them (a crash): they may hold decrypted copies.
    if (m_purpose == Purpose::Browser)
        removeLeftOpenedFolders();
    // Names and comments from archives shown as text, not HTML.
    protectRichText();
    setWindowTitle(core::applicationName());
    resize(960, 600);
    m_bookmarks = m_settings.bookmarks();

    m_diskModel->setObjectName(QStringLiteral("diskModel"));
    m_diskModel->setReadOnly(true);
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortRole(ArchiveModel::SortRole);

    m_view->setObjectName(QStringLiteral("list"));
    m_view->setRootIsDecorated(false);
    m_view->setItemsExpandable(false);
    m_view->setUniformRowHeights(true);
    m_view->setAlternatingRowColors(true);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSortingEnabled(true);
    m_view->header()->setStretchLastSection(false);
    connect(m_view, &QTreeView::activated, this, &MainWindow::activate);

    m_address->setObjectName(QStringLiteral("addressBar"));
    connect(m_address, &QLineEdit::returnPressed, this, &MainWindow::onAddressEntered);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &MainWindow::onFolderChanged);
    // A file created by a task shows up later: select it then.
    connect(m_diskModel, &QFileSystemModel::rowsInserted, this, [this]() {
        if (!m_pendingSelect.isEmpty() && !location().isInArchive() && selectByName(m_pendingSelect))
            m_pendingSelect.clear();
    });
    connect(m_diskModel, &QFileSystemModel::directoryLoaded, this, [this](const QString &path) {
        if (!m_pendingSelect.isEmpty() && !location().isInArchive() && path == location().folder) {
            selectByName(m_pendingSelect);
            m_pendingSelect.clear();
        }
    });

    createActions();
    createPlaceActions();
    createMenus();
    createToolBar();

    auto *browser = new QWidget(this);
    auto *layout = new QVBoxLayout(browser);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createNavigationBar());
    layout->addWidget(m_view);

    auto *splitter = new QSplitter(this);
    splitter->addWidget(createSidePanel());
    splitter->addWidget(browser);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({220, 740});
    setCentralWidget(splitter);
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString &message) {
        if (!m_warning.isEmpty() && message != m_warning) {
            m_warning.clear();
            applyLayout();
        }
    });
    applyLayout();
    if (m_settings.theme() != core::Theme::System)
        applyTheme(m_settings.theme());
    if (const QByteArray geometry = m_settings.windowGeometry(); !geometry.isEmpty())
        restoreGeometry(geometry);

    // Up with Backspace only in the list, so the address bar keeps it.
    auto *upKey = new QShortcut(QKeySequence(Qt::Key_Backspace), m_view);
    upKey->setContext(Qt::WidgetShortcut);
    connect(upKey, &QShortcut::activated, this, &MainWindow::goUp);
    auto *cancelKey = new QShortcut(QKeySequence(Qt::Key_Escape), m_view);
    cancelKey->setContext(Qt::WidgetShortcut);
    connect(cancelKey, &QShortcut::activated, this, [this]() {
        if (isReading()) {
            cancelReading();
            refuse(tr("Reading cancelled."));
        }
    });
    auto *addressKey = new QShortcut(QKeySequence(tr("Ctrl+L")), this);
    connect(addressKey, &QShortcut::activated, this, [this]() {
        // Shown first when hidden, as typing into it blind is no use.
        if (!m_showNavigationBarAction->isChecked())
            m_showNavigationBarAction->setChecked(true);
        m_address->setFocus();
        m_address->selectAll();
    });

    setAcceptDrops(true);
    // File managers offer dropped paths as text too, which the address bar
    // would paste: files dropped on it are the window's.
    m_address->setAcceptDrops(false);
    showDiskFolder(location().folder, QString());
    // By name, ascending (the header's default is descending). The header
    // keeps this when the list switches between disk and archive.
    m_view->sortByColumn(0, Qt::AscendingOrder);
    m_address->setText(core::addressText(location()));
    syncTree();
    updateActions();
}

MainWindow::~MainWindow()
{
    // A PEA listing still being read stops rather than keeping CeaZip open.
    if (m_pending && m_pending->stop)
        *m_pending->stop = true;
}

void MainWindow::openArchive(const QString &path)
{
    const QString archive = QFileInfo(path).absoluteFilePath();
    // Opening an archive again forgets a contents password typed since it
    // was listed: that one was never checked.
    if (m_listed.path == archive)
        m_secret = m_listed.secret;
    go(core::archiveLocation(archive), Move::Visit);
}

void MainWindow::navigate(const core::Location &location)
{
    go(location, Move::Visit);
}

void MainWindow::showTarget(const core::Target &target)
{
    go(target.location, Move::Start, target.selected);
}

void MainWindow::goBack()
{
    if (const std::optional<core::Location> target = m_history.backTarget())
        go(*target, Move::Back);
}

void MainWindow::goForward()
{
    if (const std::optional<core::Location> target = m_history.forwardTarget())
        go(*target, Move::Forward);
}

void MainWindow::goUp()
{
    const core::Location here = location();
    // The root of an archive opened from another: back in that one.
    if (here.isInArchive() && here.folder.isEmpty() && m_openedFrom.contains(here.archive)) {
        go(m_openedFrom.value(here.archive), Move::Visit, QFileInfo(here.archive).fileName());
        return;
    }
    const core::Location up = core::parent(here);
    if (up == here)
        return;
    // Select where we came from.
    QString select;
    if (here.isInArchive())
        select = here.folder.isEmpty() ? QFileInfo(here.archive).fileName()
                                       : here.folder.section(QLatin1Char('/'), -1);
    else
        select = QFileInfo(here.folder).fileName();
    go(up, Move::Visit, select);
}

core::Location MainWindow::location() const
{
    return m_history.current();
}

bool MainWindow::isReading() const
{
    return m_pending.has_value();
}

QString MainWindow::archivePath() const
{
    return location().archive;
}

bool MainWindow::browsePackages() const
{
    return m_settings.browsePackages();
}

void MainWindow::go(const core::Location &target, Move move, const QString &select,
                    std::optional<bool> flat)
{
    cancelReading();
    if (target.isInArchive()) {
        const bool shown = location().isInArchive() && location().archive == target.archive;
        if (shown || listingIsCurrent(target.archive)) {
            if (!m_model->tree().contains(target.folder)) {
                refuse(tr("%1 was not found.").arg(core::addressText(target)), move, true);
                return;
            }
            // Entering from outside: only the password the listing checked.
            // Moving inside keeps one typed for Extract or Test.
            if (!shown)
                m_secret = m_listed.secret;
            showArchiveFolder(target, select, flat);
            commit(target, move);
            return;
        }
        m_pending = PendingListing{nullptr, 0, target, move, select, core::Secret(), flat, nullptr};
        startListing();
        return;
    }

    const QFileInfo info(target.folder);
    if (!info.isDir()) {
        refuse(tr("%1 was not found.").arg(target.folder), move, true);
        return;
    }
    if (!info.isReadable() || !info.isExecutable()) {
        // Kept in Back and Forward: permissions can be given back.
        refuse(tr("%1 cannot be opened: permission denied.").arg(target.folder), move);
        return;
    }
    showDiskFolder(target.folder, select);
    commit(target, move);
}

void MainWindow::commit(const core::Location &target, Move move)
{
    switch (move) {
    case Move::Visit:
        m_history.visit(target);
        break;
    case Move::Back:
        m_history.goBack();
        break;
    case Move::Forward:
        m_history.goForward();
        break;
    case Move::Stay:
        // A refresh may land in a parent of a folder that is gone.
        m_history.replaceCurrent(target);
        break;
    case Move::Start:
        m_history = core::NavigationHistory(target);
        break;
    }
    m_address->setText(core::addressText(location()));
    syncTree();
    updateActions();
    recordHistory();
    if (target.isInArchive())
        emit archiveOpened();
}

void MainWindow::syncTree()
{
    const core::Location here = location();
    const QString folder = here.isInArchive() ? QFileInfo(here.archive).path() : here.folder;
    const QModelIndex index = m_treeModel->index(folder);
    m_tree->setCurrentIndex(index);
    m_tree->scrollTo(index);
}

void MainWindow::setFlatView(bool flat)
{
    m_settings.setArchiveView(flat ? core::ArchiveView::Flat : core::ArchiveView::Browse);
    m_settings.sync();
    if (m_view->model() != m_proxy)
        return;
    if (flat)
        m_model->showFlat();
    else
        m_model->showFolder(location().folder);
}

void MainWindow::refresh()
{
    const core::Location here = location();
    if (here.isInArchive()) {
        // Listed again even when the file looks unchanged (same time and
        // size), with the password the last listing checked. m_listed stays
        // as it is until the new listing replaces it.
        cancelReading();
        m_pending = PendingListing{nullptr, 0, here, Move::Stay, QString(), m_listed.secret,
                                   std::nullopt, nullptr};
        startListing();
        return;
    }
    // QFileSystemModel ignores the folder it shows already: make it read
    // the folder again, for disks that report no changes.
    m_diskModel->setRootPath(QString());
    go(here, Move::Stay);
}

void MainWindow::refuse(const QString &message, Move move, bool dropTarget)
{
    if (dropTarget && move == Move::Back)
        m_history.dropBackTarget();
    else if (dropTarget && move == Move::Forward)
        m_history.dropForwardTarget();
    warn(message);
    // A click in the folder tree may have moved its highlight.
    syncTree();
    m_address->setText(core::addressText(location()));
    updateActions();
}

bool MainWindow::listingIsCurrent(const QString &archive) const
{
    if (m_listed.path != archive)
        return false;
    const QFileInfo info(archive);
    return info.exists() && info.lastModified() == m_listed.modified && info.size() == m_listed.size
           && info.metadataChangeTime() == m_listed.changed;
}

void MainWindow::setListModel(QAbstractItemModel *model)
{
    if (m_view->model() == model)
        return;
    QItemSelectionModel *old = m_view->selectionModel();
    // The root index belongs to the old model.
    m_view->setRootIndex(QModelIndex());
    m_view->setModel(model);
    delete old;
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &MainWindow::updateActions);
    m_view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
}

void MainWindow::showDiskFolder(const QString &folder, const QString &select)
{
    setListModel(m_diskModel);
    m_diskModel->setRootPath(folder);
    const QModelIndex root = m_diskModel->index(folder);
    if (m_view->rootIndex() != root) {
        // What was selected in the folder left is not for this one.
        m_view->selectionModel()->clear();
        m_view->setRootIndex(root);
    }
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    m_watcher->addPath(folder);
    const QString name = QFileInfo(folder).fileName();
    setWindowTitle(QStringLiteral("%1 - %2").arg(name.isEmpty() ? folder : name,
                                                 core::applicationName()));
    m_pendingSelect = select;
    if (!select.isEmpty() && selectByName(select))
        m_pendingSelect.clear();
    // "Reading..." of a cancelled listing, or the summary of an archive left.
    statusBar()->clearMessage();
}

void MainWindow::showArchiveFolder(const core::Location &target, const QString &select,
                                   std::optional<bool> flat)
{
    if (flat) {
        // Not through setFlatView(): that saves the default.
        const QSignalBlocker blocker(m_flatAction);
        m_flatAction->setChecked(*flat);
    }
    setListModel(m_proxy);
    m_view->setRootIndex(QModelIndex());
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    m_pendingSelect.clear();
    if (m_flatAction->isChecked()) {
        // Flat rows are the same in every folder: no rebuild when moving.
        if (!m_model->isFlat())
            m_model->showFlat();
        m_model->setFolder(target.folder);
    } else {
        m_model->showFolder(target.folder);
    }
    setWindowTitle(QStringLiteral("%1 - %2").arg(QFileInfo(target.archive).fileName(),
                                                 core::applicationName()));
    showListingStatus(m_model->listing());
    for (int column = 1; column < m_proxy->columnCount(); ++column)
        m_view->resizeColumnToContents(column);
    if (!select.isEmpty())
        selectByName(select);
}

bool MainWindow::selectByName(const QString &name)
{
    const QAbstractItemModel *model = m_view->model();
    const QModelIndex root = m_view->rootIndex();
    for (int row = 0; row < model->rowCount(root); ++row) {
        const QModelIndex index = model->index(row, 0, root);
        if (index.data().toString() == name) {
            m_view->selectionModel()->setCurrentIndex(
                index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            m_view->scrollTo(index);
            return true;
        }
    }
    return false;
}

void MainWindow::activate(const QModelIndex &index)
{
    if (!index.isValid())
        return;
    if (m_view->model() == m_proxy) {
        const core::ArchiveEntry &entry = m_model->entry(m_proxy->mapToSource(index).row());
        if (entry.isFolder) {
            const core::Location target =
                core::archiveLocation(location().archive, core::ArchiveTree::normalized(entry.path));
            // A folder in the flat view: browse it, not saved as the
            // default (setFlatView() saves it).
            if (m_model->isFlat()) {
                const QSignalBlocker blocker(m_flatAction);
                m_flatAction->setChecked(false);
            }
            go(target, Move::Visit);
        } else {
            openArchivedFile(entry);
        }
        return;
    }

    const QString path = m_diskModel->filePath(index);
    const QFileInfo info(path);
    if (info.isDir()) {
        go(core::diskLocation(path), Move::Visit);
    } else if (core::canBrowse(path, browsePackages())) {
        go(core::archiveLocation(path), Move::Visit);
    } else if (core::opensAsArchive(path, browsePackages())) {
        statusBar()->showMessage(
            tr("CeaZip cannot open %1 yet: this type of archive needs a program other than 7-Zip.")
                .arg(info.fileName()));
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
}

void MainWindow::onAddressEntered()
{
    const QString text = m_address->text().trimmed();
    const std::optional<core::Target> target = core::parseAddress(
        text, QDir::homePath(), core::probeDisk,
        [this](const QString &path) { return core::canBrowse(path, browsePackages()); });
    if (!target) {
        refuse(tr("%1 was not found.").arg(text));
        return;
    }
    go(target->location, Move::Visit, target->selected);
}

void MainWindow::onFolderChanged(const QString &)
{
    const core::Location here = location();
    if (here.isInArchive() || QFileInfo(here.folder).isDir())
        return;
    // The folder shown is gone: go to the nearest folder still there.
    QString folder = here.folder;
    while (folder != QStringLiteral("/") && !QFileInfo(folder).isDir())
        folder = QFileInfo(folder).path();
    go(core::diskLocation(folder), Move::Visit);
}

void MainWindow::startListing()
{
    const QString archive = m_pending->target.archive;
    if (core::backendFor(archive) == core::Backend::Pea) {
        // Read by CeaZip in another thread: listing reads the whole archive.
        const int generation = ++m_generation;
        m_pending->generation = generation;
        auto stop = std::make_shared<std::atomic<bool>>(false);
        m_pending->stop = stop;
        auto *watcher = new QFutureWatcher<core::ArchiveListing>(this);
        connect(watcher, &QFutureWatcher<core::ArchiveListing>::finished, this,
                [this, watcher, generation]() {
                    watcher->deleteLater();
                    if (!m_pending || m_pending->generation != generation)
                        return;
                    m_pending->stop.reset();
                    showListing(watcher->result(), QString());
                });
        const core::Secret secret = m_pending->secret;
        watcher->setFuture(
            QtConcurrent::run([archive, secret, stop]() { return peaListing(archive, secret, stop); }));
        statusBar()->showMessage(tr("Reading %1...").arg(QFileInfo(archive).fileName()));
        updateActions();
        return;
    }
    if (core::backendFor(archive) == core::Backend::Ace) {
        // Read by CeaZip: unace's own list breaks on long names.
        m_pending->generation = ++m_generation;
        showListing(core::readAceListing(archive), QString());
        return;
    }
    if (core::streamToolFor(archive)) {
        // zstd and brotli list nothing: the one file is named after the
        // archive, as PeaZip shows it.
        m_pending->generation = ++m_generation;
        core::ArchiveListing listing;
        const QFileInfo info(archive);
        if (info.isFile() && info.isReadable())
            listing = core::streamListing(archive);
        else
            listing.errors << tr("The file cannot be read.");
        showListing(listing, QString());
        return;
    }
    const bool zpaq = core::backendFor(archive) == core::Backend::Zpaq;
    if (zpaq && core::zpaqNameProblem(archive)) {
        m_pending->generation = ++m_generation;
        core::ArchiveListing listing;
        listing.errors << tr("zpaq reads \"*\" and \"?\" in an archive's name as parts.");
        showListing(listing, QString());
        return;
    }
    const QString program = zpaq ? externalProgram(QStringLiteral("zpaq")) : sevenZipProgram();
    if (program.isEmpty()) {
        m_pending.reset();
        refuse(QString());
        emit archiveNotOpened();
        return;
    }
    auto *runner = new launcher::TaskRunner(this);
    const int generation = ++m_generation;
    m_pending->runner = runner;
    m_pending->generation = generation;
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, runner, generation, zpaq](const launcher::TaskResult &result) {
                runner->deleteLater();
                // A listing cancelled by moving elsewhere: ignore it.
                if (!m_pending || m_pending->generation != generation)
                    return;
                // Finished, and deleted once the event loop runs: possibly
                // inside the password prompt onListed() opens, so nothing
                // may stop it after this.
                m_pending->runner = nullptr;
                if (zpaq)
                    showListing(core::zpaqListingFromRun(result.output, result.errorOutput),
                                result.message);
                else
                    onListed(result);
            });
    statusBar()->showMessage(tr("Reading %1...").arg(QFileInfo(archive).fileName()));
    if (zpaq)
        runner->start(program, core::zpaqListArguments(archive), QByteArray());
    else
        runner->start(program, core::sevenZipListArguments(archive),
                      core::sevenZipPasswordInput(m_pending->secret.combined()));
    updateActions();
}

void MainWindow::onListed(const launcher::TaskResult &result)
{
    showListing(core::sevenZipListingFromRun(result.output, result.errorOutput), result.message);
}

void MainWindow::showListing(const core::ArchiveListing &listing, const QString &message)
{
    const QString name = QFileInfo(m_pending->target.archive).fileName();

    if (listing.needsPassword) {
        const QString prompt = m_pending->secret.isEmpty()
            ? tr("%1 is encrypted. Enter its password, keyfile or both:").arg(name)
            : tr("Wrong password or keyfile for %1. Enter them again:").arg(name);
        const int generation = m_pending->generation;
        core::Secret secret = m_pending->secret;
        const bool answered = askPassword(prompt, &secret);
        // The user may have gone elsewhere while the dialog was open.
        if (!m_pending || m_pending->generation != generation)
            return;
        if (answered) {
            m_pending->secret = secret;
            startListing();
            return;
        }
        m_pending.reset();
        refuse(tr("Opening %1 cancelled.").arg(name));
        emit archiveNotOpened();
        return;
    }

    if (!listing.valid) {
        const QString details =
            listing.errors.isEmpty() ? message : listing.errors.join(QLatin1Char('\n'));
        const Move move = m_pending->move;
        const QString archive = m_pending->target.archive;
        m_pending.reset();
        if (move == Move::Stay) {
            // Refreshing an archive that is gone or broken: its old listing
            // must not stay on screen as if it were current.
            m_listed = ListedArchive{};
            go(core::parent(core::archiveLocation(archive)), Move::Visit, name);
        }
        // Dropped from Back or Forward only when the file is gone, not for
        // a failure of the moment (7-Zip failing, a file being written).
        refuse(tr("Could not open %1.").arg(name), move, !QFileInfo(archive).isFile());
        QMessageBox::warning(this, tr("Cannot open archive"),
                             tr("%1 could not be opened.").arg(name) + QStringLiteral("\n\n")
                                 + details);
        emit archiveNotOpened();
        return;
    }

    PendingListing done = *m_pending;
    m_pending.reset();
    core::ArchiveTree tree(listing);
    if (done.move == Move::Stay) {
        // Refreshing a folder removed from the archive: the nearest that
        // is still there.
        while (!tree.contains(done.target.folder))
            done.target = core::parent(done.target);
    }
    if (!tree.contains(done.target.folder)) {
        refuse(tr("%1 was not found.").arg(core::addressText(done.target)), done.move, true);
        return;
    }
    m_model->setListing(listing, std::move(tree));
    const QFileInfo info(done.target.archive);
    m_listed = ListedArchive{done.target.archive, info.lastModified(), info.size(), done.secret,
                             info.metadataChangeTime()};
    m_secret = done.secret;
    readComment(listing);
    showArchiveFolder(done.target, done.select, done.flat);
    commit(done.target, done.move);
}

void MainWindow::cancelReading()
{
    if (!m_pending)
        return;
    if (m_pending->runner)
        m_pending->runner->stop();
    if (m_pending->stop)
        *m_pending->stop = true;
    m_pending.reset();
    updateActions();
}

void MainWindow::showListingStatus(const core::ArchiveListing &listing)
{
    const QString name = QFileInfo(m_listed.path).fileName();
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
    if (problems.isEmpty())
        statusBar()->showMessage(status);
    else
        warn(status);
}

void MainWindow::testArchive()
{
    const QString archive = archivePath();
    if (archive.isEmpty())
        return;
    if (core::backendFor(archive) == core::Backend::Pea) {
        if (!ensureContentsPassword())
            return;
        const QString program = peaProgram();
        if (!program.isEmpty())
            runTask(tr("Testing %1").arg(QFileInfo(archive).fileName()),
                    peaArguments(archive, QStringLiteral("AUTONAME"), QStringLiteral("EXTRACT2TESTB"), m_secret),
                    QString(), peaPasswordInput(m_secret.peaPassword()), program, true);
        return;
    }
    if (core::backendFor(archive) == core::Backend::Ace) {
        if (refuseEncryptedAce(archive))
            return;
        const QString program = externalProgram(QStringLiteral("unace"));
        if (!program.isEmpty())
            runTask(tr("Testing %1").arg(QFileInfo(archive).fileName()),
                    core::aceTestArguments(archive), QString(), QByteArray(), program);
        return;
    }
    if (!ensureContentsPassword())
        return;
    if (const std::optional<core::StreamTool> tool = core::streamToolFor(archive)) {
        const QString program = streamProgram(*tool);
        if (!program.isEmpty())
            runTask(tr("Testing %1").arg(QFileInfo(archive).fileName()),
                    core::streamTestArguments(*tool, core::linkTarget(archive)), QString(),
                    QByteArray(), program);
        return;
    }
    if (core::backendFor(archive) == core::Backend::Zpaq) {
        const QString program = externalProgram(QStringLiteral("zpaq"));
        if (!program.isEmpty())
            runTask(tr("Testing %1").arg(QFileInfo(archive).fileName()),
                    core::zpaqTestArguments(archive, m_model->listing().version), QString(),
                    QByteArray(), program);
        return;
    }
    forgetWrongPassword(runTask(tr("Testing %1").arg(QFileInfo(archive).fileName()),
                                core::sevenZipTestArguments(archive), QString(),
                                core::sevenZipPasswordInput(m_secret.combined())));
}

void MainWindow::extractArchive(const QString &parentFolder, bool selectedOnly)
{
    extract(parentFolder, selectedOnly, nullptr);
}

void MainWindow::extractArchiveBeside(const QString &parentFolder, const TaskEnd &end)
{
    extract(parentFolder, false, std::make_shared<Ticket>(end));
}

void MainWindow::createArchiveOf(const QStringList &inputs, const TaskEnd &end)
{
    createArchiveFrom(inputs, std::make_shared<Ticket>(end));
}

void MainWindow::closeWhenDone(launcher::TaskRunner *runner, const TicketPtr &ticket)
{
    if (!ticket)
        return;
    if (auto *dialog = qobject_cast<TaskDialog *>(runner->parent()))
        dialog->setCloseWhenSucceeded(true);
}

void MainWindow::extract(const QString &parentFolder, bool selectedOnly, const TicketPtr &ticket)
{
    // One at a time: while names are matched for one, the window takes no
    // clicks or keys, but timers and the like still come.
    if (m_stopMatching)
        return;
    const QString archive = archivePath();
    if (archive.isEmpty())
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
    options.outputDirectory = QDir(parentFolder).filePath(core::extractionFolderName(archive));
    // A file of that name there (notes.txt beside notes.txt.gz, from gzip
    // -k): another name.
    auto takenByAFile = [](const QString &path) {
        const QFileInfo info(path);
        return (info.exists() || info.isSymLink()) && !info.isDir();
    };
    if (takenByAFile(options.outputDirectory))
        options.outputDirectory += QStringLiteral("_extracted");
    if (takenByAFile(options.outputDirectory))
        options.outputDirectory = core::freeNumberedPath(options.outputDirectory, takenByAFile);
    if (ticket) {
        // Numbered at its end, as a folder ("v1.2_1", not "v1_1.2").
        const QString wanted = options.outputDirectory;
        for (int n = 1; QFileInfo::exists(options.outputDirectory) || QFileInfo(options.outputDirectory).isSymLink(); ++n)
            options.outputDirectory = wanted + QStringLiteral("_%1").arg(n);
        // Nothing to clash with but the archive's own: an item stored
        // twice (a tar added to), both kept.
        options.overwrite = core::OverwritePolicy::RenameExtracted;
    }
    // Made here for the whole archive: one folder alone in it is lifted
    // out (a selection keeps its paths in the archive's folder).
    const bool fresh = !QFileInfo::exists(options.outputDirectory) && !QFileInfo(options.outputDirectory).isSymLink();
    const bool madeHere = !selectedOnly && fresh;
    options.filters = m_settings.filters();
    if (core::backendFor(archive) == core::Backend::Ace) {
        extractAce(archive, options.outputDirectory, selectedOnly, ticket);
        return;
    }
    if (core::backendFor(archive) == core::Backend::Pea) {
        extractPea(archive, parentFolder, selectedOnly, ticket);
        return;
    }
    if (!ensureContentsPassword())
        return;
    if (const std::optional<core::StreamTool> tool = core::streamToolFor(archive)) {
        extractStream(*tool, archive, options.outputDirectory, ticket);
        return;
    }
    if (core::backendFor(archive) == core::Backend::Zpaq) {
        extractZpaq(archive, options.outputDirectory, options.items, ticket);
        return;
    }
    // A folder spelled "./d" and "d" by the files in it: 7-Zip finds each
    // by its own spelling. Spelled more ways than kept, some would be left.
    if (selectedOnly) {
        const QModelIndexList rows = m_view->selectionModel()->selectedRows();
        const auto partly = std::find_if(rows.cbegin(), rows.cend(), [](const QModelIndex &row) {
            return !row.data(ArchiveModel::SpelledFullyRole).toBool();
        });
        if (partly != rows.cend()) {
            QMessageBox::warning(this, tr("Extract"),
                                 tr("The archive names %1 in more ways than CeaZip can pass to 7-Zip, which would "
                                    "leave some of its files out. Extract the whole archive instead.")
                                     .arg(partly->data(ArchiveModel::PathRole).toString()));
            return;
        }
        options.items = selectedPaths(true);
    }
    // 7-Zip puts the archive's name for a '*' in its output folder: the
    // files would go to another folder than this.
    if (options.outputDirectory.contains(QLatin1Char('*'))) {
        QMessageBox::warning(this, tr("Extract"),
                             tr("7-Zip cannot extract into %1: it reads \"*\" in a folder's name as the "
                                "archive's name. Choose another folder.")
                                 .arg(options.outputDirectory));
        return;
    }
    // Names that are not UTF-8 matched with '?' (and wildcards on).
    const QStringList plain = core::sevenZipExtractArguments(archive, options);
    QStringList arguments = core::sevenZipMatchingUndecodable(plain);
    if (core::sevenZipReadsPatterns(arguments)) {
        // With filters, or with names matched so, 7-Zip reads these names
        // as patterns.
        QStringList names{archive};
        names << options.items;
        const auto wild = std::find_if(names.cbegin(), names.cend(), core::hasWildcards);
        if (wild != names.cend()) {
            QMessageBox::warning(
                this, tr("Extract"),
                core::sevenZipReadsPatterns(plain)
                    ? tr("%1 has \"*\" or \"?\" in its name, which the advanced filters would read as "
                         "a pattern: turn the filters off (Options menu) to extract it.")
                          .arg(*wild)
                    : tr("%1 has \"*\" or \"?\" in its name, which 7-Zip would read as a pattern: names "
                         "that are not UTF-8 are selected, and 7-Zip finds those by pattern only. Extract "
                         "them another time, or the whole archive.")
                          .arg(*wild));
            return;
        }
    }
    // That '?' matches others too (cafe.txt for caf\uFFFD.txt): left out.
    QString unnamed;
    bool cancelled = false;
    const std::optional<QStringList> alike = lookAlikes(options.items, &unnamed, &cancelled);
    if (cancelled) {
        statusBar()->showMessage(tr("Extracting cancelled: nothing extracted."));
        return;
    }
    if (!alike) {
        QMessageBox::warning(this, tr("Extract"),
                             tr("7-Zip finds names that are not UTF-8 by pattern only, and the pattern for those "
                                "selected matches %1 too, which cannot be left out. Extract the whole archive "
                                "instead.")
                                 .arg(unnamed));
        return;
    }
    for (const QString &name : *alike)
        arguments.insert(arguments.indexOf(QStringLiteral("--")), QStringLiteral("-x!") + name);
    // A compressed tarball: its tar, unless one of that name was there
    // before 7-Zip started (the user's own, which Skip leaves).
    const QList<core::ArchiveEntry> &entries = m_model->listing().entries;
    QString tar;
    if (entries.size() == 1 && !entries.first().isFolder
        && entries.first().path.endsWith(QStringLiteral(".tar"), Qt::CaseInsensitive)) {
        tar = QDir(options.outputDirectory).filePath(entries.first().path);
        if (QFileInfo::exists(tar) || QFileInfo(tar).isSymLink())
            tar.clear();
    }
    launcher::TaskRunner *runner = runTask(tr("Extracting %1").arg(QFileInfo(archive).fileName()), arguments,
                                           options.outputDirectory, core::sevenZipPasswordInput(m_secret.combined()));
    forgetWrongPassword(runner);
    if (!runner)
        return;
    // A selection 7-Zip finds none of is not "done".
    runner->setNothingProcessedIsAWarning(selectedOnly);
    closeWhenDone(runner, ticket);
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, runner, folder = options.outputDirectory, madeHere, fresh, tar, ticket](const launcher::TaskResult &result) {
                if (result.succeeded())
                    afterExtraction(folder, madeHere, fresh, tar, runner, ticket);
                else if (fresh)
                    recordOwnExtraction(folder);
            });
}

std::optional<QStringList> MainWindow::lookAlikes(const QStringList &items, QString *unnamed, bool *cancelled)
{
    *cancelled = false;
    const QList<core::ArchiveEntry> &listed = m_model->listing().entries;
    // None not UTF-8: nothing to match.
    if (std::none_of(items.cbegin(), items.cend(),
                     [](const QString &item) { return item.contains(QChar::ReplacementCharacter); }))
        return core::sevenZipLookAlikes(items, listed, unnamed);
    struct Found
    {
        std::optional<QStringList> alike;
        QString unnamed;
        bool cancelled = false;
    };
    auto stop = std::make_shared<std::atomic<bool>>(false);
    QFutureWatcher<Found> watcher;
    QEventLoop loop;
    connect(&watcher, &QFutureWatcher<Found>::finished, &loop, &QEventLoop::quit);
    // Copies (shared, never written): read there however the window goes
    // on meanwhile.
    watcher.setFuture(QtConcurrent::run([items, entries = listed, stop, hook = lookAlikesHookForTests]() {
        if (hook)
            hook(*stop);
        Found found;
        found.alike = core::sevenZipLookAlikes(items, entries, &found.unnamed, stop.get(), &found.cancelled);
        return found;
    }));
    // Closing the window stops it too, nothing extracted; closed after.
    bool closed = false;
    m_stopMatching = [&closed, &loop, stop]() {
        closed = true;
        *stop = true;
        loop.quit();
    };
    const auto waited = qScopeGuard([this]() { m_stopMatching = nullptr; });
    // Most are done in no time: nothing shown, and the window takes no
    // clicks or keys meanwhile (kept for later), as if it did it itself.
    // Then a dialog, which keeps them from the window.
    bool slow = false;
    QTimer::singleShot(400, &loop, [&loop, &slow]() {
        slow = true;
        loop.quit();
    });
    if (!watcher.isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (slow && !closed && !watcher.isFinished()) {
        QProgressDialog progress(QString(), tr("Cancel"), 0, 0, this);
        plainLabelFor(&progress);
        progress.setLabelText(tr("Matching names that are not UTF-8..."));
        progress.setWindowModality(Qt::WindowModal);
        connect(&progress, &QProgressDialog::canceled, &loop, [stop, &loop]() {
            *stop = true;
            loop.quit();
        });
        progress.show();
        if (!watcher.isFinished())
            loop.exec();
    }
    // Cancelled or closed: it stops soon, the window meanwhile taking no
    // clicks or keys again (the dialog gone), so the note shown after is
    // the last.
    if (*stop && !watcher.isFinished()) {
        QEventLoop ending;
        connect(&watcher, &QFutureWatcher<Found>::finished, &ending, &QEventLoop::quit);
        ending.exec(QEventLoop::ExcludeUserInputEvents);
    }
    // Ended otherwise (CeaZip quitting): stopped, and waited for, as it
    // is when cancelled (soon).
    if (!watcher.isFinished())
        *stop = true;
    watcher.waitForFinished();
    if (closed)
        QTimer::singleShot(0, this, [this]() { close(); });
    Found found = watcher.result();
    if (found.cancelled || *stop) {
        *cancelled = true;
        return std::nullopt;
    }
    if (!found.alike)
        *unnamed = found.unnamed;
    return found.alike;
}

void MainWindow::afterExtraction(const QString &folder, bool madeHere, bool fresh, const QString &tar,
                                 launcher::TaskRunner *runner, const TicketPtr &ticket)
{
    QPointer<TaskDialog> dialog = qobject_cast<TaskDialog *>(runner->parent());
    const QFileInfoList inside =
        QDir(folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    if (!tar.isEmpty() && inside.size() == 1 && inside.first().isFile() && !inside.first().isSymLink()
        && inside.first().fileName() == QFileInfo(tar).fileName()) {
        // In a window of its own, once this one is closed.
        if (dialog)
            dialog->close();
        QTimer::singleShot(0, this, [this, tar, folder, madeHere, fresh, ticket]() {
            core::SevenZipExtractOptions options;
            options.overwrite = ticket ? core::OverwritePolicy::RenameExtracted : m_settings.overwritePolicy();
            options.outputDirectory = folder;
            launcher::TaskRunner *untarring = runTask(tr("Extracting %1").arg(QFileInfo(tar).fileName()),
                                                      core::sevenZipExtractArguments(tar, options), folder, QByteArray());
            if (!untarring)
                return;
            closeWhenDone(untarring, ticket);
            connect(untarring, &launcher::TaskRunner::finished, this,
                    [this, untarring, tar, folder, madeHere, fresh, ticket](const launcher::TaskResult &result) {
                        if (!result.succeeded()) {
                            if (fresh)
                                recordOwnExtraction(folder);
                            return; // The tar is kept.
                        }
                        QFile::remove(tar);
                        afterExtraction(folder, madeHere, fresh, QString(), untarring, ticket);
                    });
        });
        return;
    }
    if (ticket)
        ticket->done = true;
    if (!madeHere) {
        if (fresh)
            recordOwnExtraction(folder);
        return;
    }
    const QString lifted = core::liftSingleFolder(folder);
    if (dialog && lifted != folder)
        dialog->setOutputFolder(lifted);
    recordOwnExtraction(lifted);
}

void MainWindow::recordOwnExtraction(const QString &path)
{
    if (!m_openedFiles || !path.startsWith(m_openedFiles->path() + QLatin1Char('/')))
        return;
    QStringList files;
    if (QFileInfo(path).isFile()) {
        files << path;
    } else {
        QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext())
            files << it.next();
    }
    // Not written: they are offered on closing, as saved there.
    recordOpenedFiles(m_openedFiles->path(), files);
}

void MainWindow::extractStream(core::StreamTool tool, const QString &archive,
                               const QString &parentFolder, const TicketPtr &ticket)
{
    const QString program = streamProgram(tool);
    if (program.isEmpty())
        return;
    // Taken: also by a link to nothing, which the tools refuse.
    auto taken = [](const QString &path) {
        const QFileInfo info(path);
        return info.exists() || info.isSymLink();
    };
    auto takenByAFile = [](const QString &path) {
        const QFileInfo info(path);
        return (info.exists() || info.isSymLink()) && !info.isDir();
    };
    // zstd and brotli keep the file they compress: "notes.txt" beside
    // "notes.txt.zst" leaves the folder that name.
    QString folder = parentFolder;
    if (takenByAFile(folder))
        folder += QStringLiteral("_extracted");
    if (takenByAFile(folder))
        folder = core::freeNumberedPath(folder, takenByAFile);
    const bool madeHere = !taken(folder);
    if (!QDir().mkpath(folder)) {
        QMessageBox::warning(this, tr("Cannot extract"), tr("%1 could not be created.").arg(folder));
        return;
    }
    const QString item = core::streamListing(archive).entries.first().path;
    const QString output = QDir(folder).filePath(item);
    const core::OverwritePolicy policy = m_settings.overwritePolicy();
    if (taken(output) && policy == core::OverwritePolicy::Skip) {
        statusBar()->showMessage(tr("%1 exists already: kept, nothing extracted.").arg(output));
        return;
    }
    // Written beside it under another name, and put in place only once
    // whole: a broken archive or Stop leaves what was there.
    const QString part = core::freeNumberedPath(
        QDir(folder).filePath(QLatin1Char('.') + item + QStringLiteral(".part")), taken);
    launcher::TaskRunner *runner =
        runTask(tr("Extracting %1").arg(QFileInfo(archive).fileName()),
                core::streamExtractArguments(tool, core::linkTarget(archive), part), folder,
                QByteArray(), program);
    if (!runner)
        return;
    closeWhenDone(runner, ticket);
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, runner, part, output, policy, taken, folder, madeHere, ticket](const launcher::TaskResult &result) {
                if (!result.succeeded()) {
                    QFile::remove(part);
                    return;
                }
                // The overwrite policy, as 7-Zip's -ao switches apply it.
                QString target = output;
                if (taken(output)) {
                    bool cleared = true;
                    switch (policy) {
                    case core::OverwritePolicy::Skip: // A file that appeared meanwhile.
                    case core::OverwritePolicy::RenameExtracted:
                        target = core::freeNumberedPath(output, taken);
                        break;
                    case core::OverwritePolicy::RenameExisting:
                        cleared = QFile::rename(output, core::freeNumberedPath(output, taken));
                        break;
                    case core::OverwritePolicy::Overwrite:
                        cleared = QFile::remove(output);
                        break;
                    }
                    if (!cleared) {
                        QFile::remove(part);
                        QMessageBox::warning(this, tr("Cannot extract"),
                                             tr("%1 could not be replaced.").arg(output));
                        return;
                    }
                }
                if (!QFile::rename(part, target)) {
                    QMessageBox::warning(this, tr("Cannot extract"),
                                         tr("%1 could not be written.").arg(target));
                    QFile::remove(part);
                    return;
                }
                // Written here just now: the user's own tar is not taken
                // for it.
                recordOwnExtraction(target);
                afterExtraction(folder, madeHere, madeHere,
                                target.endsWith(QStringLiteral(".tar"), Qt::CaseInsensitive) ? target : QString(),
                                runner, ticket);
            });
}

void MainWindow::extractZpaq(const QString &archive, const QString &folder,
                             const QStringList &selected, const TicketPtr &ticket)
{
    const QList<core::ArchiveEntry> &entries = m_model->listing().entries;
    QStringList items;
    if (!selected.isEmpty()) {
        items = core::zpaqSelection(selected, entries);
        if (items.isEmpty()) {
            QMessageBox::warning(this, tr("Cannot extract"),
                                 tr("zpaq cannot extract some of the selected items by name. "
                                    "Extract the whole archive instead."));
            return;
        }
    }
    const QString program = externalProgram(QStringLiteral("zpaq"));
    if (program.isEmpty())
        return;
    const int version = m_model->listing().version;
    // zpaq writes "../" names where they lead.
    checkZpaqNames(archive, version, [this, archive, folder, program, items, version, ticket]() {
        extractThroughStaging(
            archive, folder, program,
            [&](const QString &staging) { return core::zpaqExtractArguments(archive, staging, items, version); },
            true, ticket);
    });
}

void MainWindow::checkZpaqNames(const QString &archive, int version, const std::function<void()> &then)
{
    if (listingIsCurrent(archive)) {
        if (!refuseUnsafeNames(archive, core::unsafeZpaqPaths(m_model->listing().entries)))
            then();
        return;
    }
    // Changed since it was listed (replaced, perhaps): its names now.
    const QString program = externalProgram(QStringLiteral("zpaq"));
    if (program.isEmpty())
        return;
    // In a task's window: Stop, and no second extraction meanwhile.
    launcher::TaskRunner *runner = runTask(tr("Reading %1").arg(QFileInfo(archive).fileName()),
                                           core::zpaqListArguments(archive, version), QString(), QByteArray(),
                                           program, true);
    if (!runner)
        return;
    if (auto *dialog = qobject_cast<TaskDialog *>(runner->parent()))
        dialog->setCloseWhenSucceeded(true);
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, archive, then](const launcher::TaskResult &result) {
                if (result.stopped)
                    return;
                const core::ArchiveListing listing = core::zpaqListingFromRun(result.output, result.errorOutput);
                if (!result.completed() || !listing.valid) {
                    QMessageBox::warning(this, tr("Cannot extract"),
                                         tr("%1 changed since it was opened and could not be read again: "
                                            "nothing was extracted.")
                                             .arg(QFileInfo(archive).fileName()));
                    return;
                }
                if (refuseUnsafeNames(archive, core::unsafeZpaqPaths(listing.entries)))
                    return;
                // After this window closes, for the extraction's own.
                QTimer::singleShot(0, this, then);
            });
}

void MainWindow::forgetWrongPassword(launcher::TaskRunner *runner)
{
    if (!runner)
        return;
    connect(runner, &launcher::TaskRunner::finished, this, [this](const launcher::TaskResult &result) {
        // Asked again next time, not tried with the wrong one.
        if (!result.completed() && core::sevenZipOutputReportsWrongPassword(result.output + result.errorOutput))
            m_secret = m_listed.secret;
    });
}

bool MainWindow::refuseUnsafeNames(const QString &archive, const QStringList &unsafe)
{
    if (unsafe.isEmpty())
        return false;
    QMessageBox::warning(
        this, tr("Cannot extract"),
        tr("%1 has names leading out of the folder it would be extracted to, so nothing "
           "was extracted:\n\n%2")
            .arg(QFileInfo(archive).fileName(), unsafe.mid(0, 10).join(QLatin1Char('\n'))));
    return true;
}

bool MainWindow::refuseEncryptedAce(const QString &archive)
{
    if (!m_model->listing().encrypted)
        return false;
    // unace takes the password on its command line, where other users can
    // read it, or asks for it on a terminal CeaZip does not have.
    QMessageBox::warning(this, tr("Encrypted archive"),
                         tr("%1 is encrypted. CeaZip cannot test or extract encrypted ACE "
                            "archives yet.")
                             .arg(QFileInfo(archive).fileName()));
    return true;
}

void MainWindow::extractAce(const QString &archive, const QString &folder, bool selectedOnly, const TicketPtr &ticket)
{
    if (selectedOnly) {
        // As in PeaZip, which leaves ACE out of partial extraction.
        QMessageBox::warning(this, tr("Cannot extract"),
                             tr("ACE archives are extracted whole: use Extract instead."));
        return;
    }
    // unace writes "../" names where they lead, and absolute names there:
    // checked in the listing, which must be the file's as it is.
    if (!listingIsCurrent(archive)) {
        QMessageBox::warning(this, tr("Cannot extract"),
                             tr("%1 changed since it was opened: it was listed again, extract it again.")
                                 .arg(QFileInfo(archive).fileName()));
        refresh();
        return;
    }
    if (refuseUnsafeNames(archive, core::unsafeAcePaths(m_model->listing().entries))
        || refuseEncryptedAce(archive))
        return;
    const QString program = externalProgram(QStringLiteral("unace"));
    if (program.isEmpty())
        return;
    extractThroughStaging(
        archive, folder, program,
        [&](const QString &staging) { return core::aceExtractArguments(archive, staging); }, false, ticket);
}

QString MainWindow::peaProgram()
{
    const QString beside = QCoreApplication::applicationDirPath() + QStringLiteral("/ceazip-pea");
    if (QFileInfo(beside).isExecutable())
        return beside;
    const QString program = QStandardPaths::findExecutable(QStringLiteral("ceazip-pea"));
    if (program.isEmpty()) {
        QMessageBox::warning(this, tr("%1 not found").arg(QStringLiteral("ceazip-pea")),
                             tr("CeaZip uses its own ceazip-pea program for PEA archives, and it "
                                "was not found. Reinstall CeaZip."));
    }
    return program;
}

void MainWindow::extractPea(const QString &archive, const QString &parentFolder, bool selectedOnly,
                            const TicketPtr &ticket)
{
    if (selectedOnly) {
        // As in PeaZip, which extracts PEA archives whole.
        QMessageBox::warning(this, tr("Cannot extract"),
                             tr("PEA archives are extracted whole: use Extract instead."));
        return;
    }
    if (!ensureContentsPassword())
        return;
    const QString program = peaProgram();
    if (program.isEmpty())
        return;
    // A new folder named after the archive, " - 1"... when taken, as unpea
    // makes it; named here so the task window opens the right one.
    const QString name = core::extractionFolderName(archive);
    QString folder = QDir(parentFolder).filePath(name);
    for (int n = 1; QFileInfo::exists(folder); ++n)
        folder = QDir(parentFolder).filePath(name + QStringLiteral(" - %1").arg(n));
    launcher::TaskRunner *runner =
        runTask(tr("Extracting %1").arg(QFileInfo(archive).fileName()),
                peaArguments(archive, folder, QStringLiteral("EXTRACT2DIR"), m_secret), folder,
                peaPasswordInput(m_secret.peaPassword()), program, true);
    if (runner) {
        closeWhenDone(runner, ticket);
        connect(runner, &launcher::TaskRunner::finished, this, [this, folder, ticket](const launcher::TaskResult &result) {
            recordOwnExtraction(folder);
            if (ticket)
                ticket->done = result.succeeded();
        });
    }
}

void MainWindow::openArchivedFile(const core::ArchiveEntry &entry)
{
    const QString archive = location().archive;
    const core::Backend backend = core::backendFor(archive);
    const std::optional<core::StreamTool> tool = core::streamToolFor(archive);
    if (backend == core::Backend::Pea) {
        // ceazip-pea extracts the whole archive, as PeaZip's pea.
        statusBar()->showMessage(
            tr("PEA archives are extracted whole: extract the archive to open %1.").arg(entry.name));
        return;
    }
    if (backend == core::Backend::Ace) {
        // unace has no partial extraction; PeaZip opens an ACE file only
        // when it is the archive's only one.
        statusBar()->showMessage(
            tr("ACE archives are extracted whole: extract the archive to open %1.").arg(entry.name));
        return;
    }
    QStringList zpaqItems;
    if (backend == core::Backend::Zpaq) {
        zpaqItems = core::zpaqSelection({entry.path}, m_model->listing().entries);
        if (zpaqItems.isEmpty() || !listingIsCurrent(archive)
            || !core::unsafeZpaqPaths(m_model->listing().entries).isEmpty()) {
            statusBar()->showMessage(tr("Extract the archive to open %1.").arg(entry.name));
            return;
        }
    }
    if (!tool && backend != core::Backend::Zpaq && !ensureContentsPassword())
        return;

    // Found first, so nothing is made for a program that is missing.
    QString program;
    if (tool) {
        program = streamProgram(*tool);
        if (program.isEmpty())
            return;
    } else if (backend == core::Backend::Zpaq) {
        program = externalProgram(QStringLiteral("zpaq"));
        if (program.isEmpty())
            return;
    } // 7-Zip: found by runTask().

    if (!m_openedFiles) {
        // On disk with the cache: /tmp is often memory, and files opened
        // from archives can be large.
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        QDir().mkpath(cache);
        m_openedFiles = std::make_unique<QTemporaryDir>(cache + QStringLiteral("/opened-XXXXXX"));
        if (m_openedFiles->isValid()) {
            m_openedLock = std::make_unique<QLockFile>(m_openedFiles->filePath(QStringLiteral(".lock")));
            m_openedLock->tryLock(0);
        }
        if (!m_openedFiles->isValid()) {
            m_openedFiles.reset();
            QMessageBox::warning(this, tr("Cannot open"),
                                 tr("No temporary folder could be made to extract %1 to.")
                                     .arg(entry.name));
            return;
        }
    }
    const QString folder = m_openedFiles->filePath(QString::number(++m_openedCount));
    if (!QDir().mkpath(folder)) {
        QMessageBox::warning(this, tr("Cannot open"), tr("%1 could not be created.").arg(folder));
        return;
    }

    QStringList arguments;
    QByteArray input;
    QString output;
    if (tool) {
        output = QDir(folder).filePath(entry.path);
        arguments = core::streamExtractArguments(*tool, core::linkTarget(archive), output);
    } else if (backend == core::Backend::Zpaq) {
        output = QDir(folder).filePath(core::ArchiveTree::normalized(entry.path));
        arguments = core::zpaqExtractArguments(archive, folder, zpaqItems,
                                               m_model->listing().version);
    } else {
        core::SevenZipExtractOptions options;
        options.outputDirectory = folder;
        options.keepPaths = false; // Only the file, under its own name.
        options.items = {entry.path};
        arguments = core::sevenZipExtractArguments(archive, options);
        input = core::sevenZipPasswordInput(m_secret.combined());
        output = QDir(folder).filePath(entry.name);
    }

    // The task's window shows progress and Stop, and is modal: nothing
    // else starts meanwhile. It closes by itself once the file is out.
    launcher::TaskRunner *runner =
        runTask(tr("Opening %1").arg(entry.name), arguments, QString(), input, program);
    if (!runner)
        return;
    if (auto *dialog = qobject_cast<TaskDialog *>(runner->parent()))
        dialog->setCloseWhenSucceeded(true);
    const QString name = entry.name;
    const bool sevenZip = program.isEmpty();
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, name, output, folder, sevenZip](const launcher::TaskResult &result) {
                if (!result.succeeded()) {
                    // Nothing left in it to offer on closing.
                    QDir(folder).removeRecursively();
                    // Asked again next time, not tried with the wrong one.
                    if (sevenZip && core::sevenZipOutputReportsWrongPassword(result.output)) {
                        m_secret = m_listed.secret;
                        QMessageBox::warning(this, tr("Cannot open"),
                                             tr("Wrong password for %1.").arg(name));
                    }
                    return;
                }
                if (!QFileInfo(output).isFile()) {
                    QDir(folder).removeRecursively();
                    QMessageBox::warning(this, tr("Cannot open"),
                                         tr("%1 could not be extracted to open it.").arg(name));
                    return;
                }
                // Opened, not run: a script or a .desktop file keeps no
                // executable bit.
                QFile::setPermissions(output, QFile::permissions(output)
                                                  & ~(QFile::ExeOwner | QFile::ExeUser
                                                      | QFile::ExeGroup | QFile::ExeOther));
                // As it is now: changed later, it is offered on closing, and
                // kept on start after a crash.
                // Not recorded: not shown either, since an opening with
                // nothing recorded is taken for one a crash broke off.
                QStringList written;
                QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
                while (it.hasNext())
                    written << it.next();
                if (!recordOpenedFiles(m_openedFiles->path(), written)) {
                    QDir(folder).removeRecursively();
                    QMessageBox::warning(this, tr("Cannot open"),
                                         tr("%1 could not be recorded in %2.")
                                             .arg(name, QDir(m_openedFiles->path()).filePath(kManifest)));
                    return;
                }
                if (core::canBrowse(output, browsePackages())) {
                    // Kept by the cleaned path that Up looks it up by.
                    const core::Location opened = core::archiveLocation(output);
                    m_openedFrom.insert(opened.archive, location());
                    go(opened, Move::Visit);
                } else {
                    QDesktopServices::openUrl(QUrl::fromLocalFile(output));
                }
            });
}

void MainWindow::extractThroughStaging(
    const QString &archive, const QString &folder, const QString &program,
    const std::function<QStringList(const QString &staging)> &arguments, bool sevenZipStyle,
    const TicketPtr &ticket)
{
    // zpaq and unace only skip, overwrite or ask about what is there: they
    // write to a hidden folder beside, moved into place with the overwrite
    // policy once whole.
    auto taken = [](const QString &path) {
        const QFileInfo info(path);
        return info.exists() || info.isSymLink();
    };
    const QFileInfo out(folder);
    QString staging =
        out.dir().filePath(QLatin1Char('.') + out.fileName() + QStringLiteral(".part"));
    if (taken(staging))
        staging = core::freeNumberedPath(staging, taken);
    const bool fresh = !taken(folder);
    launcher::TaskRunner *runner = runTask(tr("Extracting %1").arg(QFileInfo(archive).fileName()),
                                           arguments(staging), folder, QByteArray(), program, sevenZipStyle);
    if (!runner)
        return;
    closeWhenDone(runner, ticket);
    const core::OverwritePolicy policy = m_settings.overwritePolicy();
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, staging, folder, policy, fresh, tool = QFileInfo(program).fileName(),
             ticket](const launcher::TaskResult &result) {
                if (!result.completed()) {
                    QDir(staging).removeRecursively();
                    return;
                }
                if (!result.succeeded()) {
                    // zpaq's 1 is a name it could not write, or damaged
                    // data: what it wrote is kept, not moved over files
                    // already there.
                    core::dropUnsafeModes(staging);
                    QMessageBox::warning(this, tr("Extract"),
                                         tr("%1 reported errors. What it extracted is in %2, not moved into place: "
                                            "check it before using it.")
                                             .arg(tool, staging));
                    return;
                }
                // zpaq gives each item the mode stored with it: setuid, or
                // writable by all, from anyone's archive.
                core::dropUnsafeModes(staging);
                const QStringList failed = core::mergeInto(staging, folder, policy);
                if (fresh)
                    recordOwnExtraction(folder);
                if (ticket)
                    ticket->done = failed.isEmpty();
                if (!failed.isEmpty()) {
                    QMessageBox::warning(
                        this, tr("Cannot extract"),
                        tr("These could not be written; what was extracted for them is in "
                           "%1:\n\n%2")
                            .arg(staging, failed.mid(0, 10).join(QLatin1Char('\n'))));
                }
            });
}

QString MainWindow::streamProgram(core::StreamTool tool)
{
    return externalProgram(core::streamToolName(tool));
}

QString MainWindow::externalProgram(const QString &name)
{
    const QString program = QStandardPaths::findExecutable(name);
    if (program.isEmpty()) {
        QMessageBox::warning(this, tr("%1 not found").arg(name),
                             tr("CeaZip uses %1 for this type of archive, and it was not found.\n\n"
                                "Install your distribution's \"%1\" package.")
                                 .arg(name));
    }
    return program;
}

bool MainWindow::askPassword(const QString &prompt, core::Secret *secret)
{
    PasswordDialog dialog(prompt, this);
    dialog.setSecret(*secret);
    dialog.setSavedPasswords(m_savedPasswords);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    const std::optional<core::Secret> given = dialog.secret();
    if (!given)
        return false; // The keyfile went while the dialog closed.
    *secret = *given;
    return true;
}

bool MainWindow::ensureContentsPassword()
{
    if (!m_model->listing().encrypted || !m_secret.isEmpty())
        return true;
    // Not kept with the listing: nothing checks it before the task runs.
    return askPassword(tr("%1 has encrypted contents. Enter its password, keyfile or both:")
                           .arg(QFileInfo(archivePath()).fileName()),
                       &m_secret);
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

launcher::TaskRunner *MainWindow::runTask(const QString &title, const QStringList &arguments,
                                          const QString &outputFolder, const QByteArray &input,
                                          const QString &tool, bool sevenZipStyle)
{
    const QString program = tool.isEmpty() ? sevenZipProgram() : tool;
    if (program.isEmpty())
        return nullptr;
    auto *runner = new launcher::TaskRunner;
    auto *dialog = new TaskDialog(title, runner, this);
    runner->setParent(dialog);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setOutputFolder(outputFolder);
    runner->setSevenZipExitCodes(tool.isEmpty() || sevenZipStyle);
    dialog->open();
    runner->start(program, arguments, input);
    return runner;
}

void MainWindow::createArchive()
{
    if (location().isInArchive() || m_view->model() != m_diskModel)
        return;
    QStringList inputs;
    const QModelIndexList rows = m_view->selectionModel()->selectedRows();
    for (const QModelIndex &row : rows) {
        if (row.parent() == m_view->rootIndex())
            inputs << m_diskModel->filePath(row);
    }
    if (inputs.isEmpty()) {
        statusBar()->showMessage(tr("Select the files and folders to add first."));
        return;
    }
    createArchiveFrom(inputs);
}

namespace {

// The local files a drag carries; empty when it carries anything else.
QStringList droppedFiles(const QMimeData *data)
{
    QStringList paths;
    if (!data || !data->hasUrls())
        return paths;
    for (const QUrl &url : data->urls()) {
        if (!url.isLocalFile())
            return {};
        paths << QFileInfo(url.toLocalFile()).absoluteFilePath();
    }
    return paths;
}

} // namespace

namespace {

// Accepted as a copy whatever the source proposes: a file manager may
// delete what it was told was moved, and CeaZip only reads it.
bool acceptAsCopy(QDropEvent *event)
{
    if (!(event->possibleActions() & Qt::CopyAction)
        || droppedFiles(event->mimeData()).isEmpty())
        return false;
    event->setDropAction(Qt::CopyAction);
    event->accept();
    return true;
}

} // namespace

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    acceptAsCopy(event);
}

void MainWindow::dragMoveEvent(QDragMoveEvent *event)
{
    acceptAsCopy(event);
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (!acceptAsCopy(event))
        return;
    const QStringList paths = droppedFiles(event->mimeData());
    // Handled once the drop is over: the file manager is not kept waiting
    // on a dialog.
    QWidget *under = childAt(event->position().toPoint());
    const bool onBookmarks = under && m_bookmarkList->isAncestorOf(under);
    QTimer::singleShot(0, this, [this, paths, onBookmarks]() {
        if (onBookmarks)
            bookmarkPaths(paths);
        else if (paths.size() == 1 && core::canBrowse(paths.first(), browsePackages()))
            go(core::archiveLocation(paths.first()), Move::Visit);
        else
            createArchiveFrom(paths); // PeaZip adds into an archive shown; CeaZip cannot yet.
    });
}

void MainWindow::createArchiveFrom(const QStringList &inputs, const TicketPtr &ticket)
{
    // Found before asking anything.
    const QString program = sevenZipProgram();
    if (program.isEmpty())
        return;
    CreateArchiveDialog dialog(inputs, m_settings, this);
    dialog.setProgram(program);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString archive = dialog.archivePath();
    const core::SevenZipAddOptions options = dialog.options();
    // What reads the inputs: 7-Zip writing a tar, with TAR before.
    const core::ArchiveType reader = options.tarBefore ? core::ArchiveType::Tar : options.type;
    // zip, tar, wim and the single-file types read a pipe as a file, and
    // wait on it forever (7z, zpaq and PEA leave it out or fail).
    if (reader != core::ArchiveType::SevenZip && reader != core::ArchiveType::Zpaq
        && reader != core::ArchiveType::Pea) {
        // gzip, bzip2 and xz read what a link names.
        const bool single = reader == core::ArchiveType::Gzip || reader == core::ArchiveType::Bzip2
                            || reader == core::ArchiveType::Xz;
        const QStringList special = core::specialFiles(dialog.inputs(), 10, single);
        if (!special.isEmpty()) {
            QMessageBox::warning(this, tr("Cannot add"),
                                 tr("These are pipes, sockets or devices, which a %1 archive cannot hold: move "
                                    "them out, or choose 7z.\n\n%2")
                                     .arg(core::archiveExtension(reader).remove(QLatin1Char('.')), special.join(QLatin1Char('\n'))));
            return;
        }
    }
    // Read when accepted: it may have gone since.
    const std::optional<core::Secret> secret = dialog.secret();
    if (!secret) {
        QMessageBox::warning(this, tr("Keyfile"), tr("The keyfile could not be read."));
        return;
    }
    if (options.tarBefore)
        startTarBefore(archive, dialog.inputs(), options, *secret, ticket);
    else
        startCreating(archive, dialog.inputs(), options, *secret, nullptr, ticket);
}

QString MainWindow::creatorProgram(core::ArchiveType type)
{
    if (core::sevenZipWrites(type))
        return sevenZipProgram();
    if (type == core::ArchiveType::Pea)
        return peaProgram();
    if (const std::optional<core::StreamTool> tool = core::streamToolForType(type))
        return streamProgram(*tool);
    return externalProgram(type == core::ArchiveType::Upx ? QStringLiteral("upx") : QStringLiteral("zpaq"));
}

void MainWindow::startTarBefore(const QString &archive, const QStringList &inputs,
                                const core::SevenZipAddOptions &options, const core::Secret &secret,
                                const TicketPtr &ticket)
{
    // Found before a tar that may take long.
    if (creatorProgram(options.type).isEmpty())
        return;
    const core::CreateStages stages = core::createArchiveStages(options);
    const QString parent = core::tarBeforeFolder(archive, inputs, CreateArchiveDialog::otherTarFolders());
    QDir().mkpath(parent);
    // Removed with the last of the tasks using it.
    const auto tarFolder = std::make_shared<QTemporaryDir>(parent + QStringLiteral("/.ceazip-tar-XXXXXX"));
    if (!tarFolder->isValid()) {
        QMessageBox::warning(this, tr("Add to archive"),
                             tr("No temporary folder could be made in %1 for the tar.").arg(parent));
        return;
    }
    const QString tar = tarFolder->filePath(core::innerTarName(archive, options.type));
    QStringList arguments = core::sevenZipAddArguments(tar, inputs, stages.tarOptions);
    std::unique_ptr<QTemporaryFile> list;
    if (!spillToListFile(arguments, inputs, true, list))
        return;
    launcher::TaskRunner *runner =
        runTask(tr("Creating %1").arg(QFileInfo(tar).fileName()), arguments, QString(), QByteArray());
    if (!runner)
        return;
    if (list)
        list.release()->setParent(runner);
    // With warnings it stays, to be read once the archive is made.
    if (auto *dialog = qobject_cast<TaskDialog *>(runner->parent()))
        dialog->setCloseWhenSucceeded(true);
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, archive, tar, stages, secret, tarFolder, ticket](const launcher::TaskResult &result) {
                if (!result.completed()) {
                    tarFolder->remove();
                    return;
                }
                // In a window of its own, once this one is closed.
                QTimer::singleShot(0, this, [this, archive, tar, stages, secret, tarFolder, ticket]() {
                    // The name may have been taken while the tar was made.
                    const QString free =
                        core::uniqueArchivePath(archive, stages.archiveOptions.volumeSize > 0,
                                                [](const QString &path) { return QFileInfo::exists(path); });
                    startCreating(free, {tar}, stages.archiveOptions, secret, tarFolder, ticket);
                });
            });
}

void MainWindow::startCreating(const QString &archive, const QStringList &inputs,
                               const core::SevenZipAddOptions &options, const core::Secret &secret,
                               const std::shared_ptr<QTemporaryDir> &tarFolder, const TicketPtr &ticket)
{
    const QString program = creatorProgram(options.type);
    if (program.isEmpty())
        return;
    const QString folder = QFileInfo(archive).absolutePath();
    const bool pea = options.type == core::ArchiveType::Pea;
    // Split archives start with their first volume.
    const QString created = pea ? QFileInfo(core::peaFirstVolume(archive, options.volumeSize > 0)).fileName()
                                : QFileInfo(archive).fileName()
                                      + (options.volumeSize > 0 ? QStringLiteral(".001") : QString());
    core::CreateCommand command = core::createArchiveCommand(program, archive, inputs, options);
    command.program = program;
    QByteArray input;
    // ceazip-pea removes what it wrote when it fails or is stopped.
    if (pea)
        input = options.encrypt ? peaPasswordInput(secret.peaPassword()) : QByteArray();
    else if (core::sevenZipWrites(options.type))
        input = core::sevenZipAddPasswordInput(secret.combined());
    // zpaq's codes are 7-Zip's: 1 is a warning (a file it could not read).
    const bool sevenZipStyle = pea || core::sevenZipWrites(options.type) || options.type == core::ArchiveType::Zpaq;
    // Inputs too many for the command line: 7-Zip and ceazip-pea read a
    // list; zpaq and the single-file tools cannot.
    std::unique_ptr<QTemporaryFile> list;
    if (core::commandLineTooLong(command.arguments) && !pea && !core::sevenZipWrites(options.type)) {
        QMessageBox::warning(this, tr("Add to archive"),
                             tr("Too many items for one command: put them in a folder and add that."));
        return;
    }
    if (!spillToListFile(command.arguments, inputs, !pea, list))
        return;
    launcher::TaskRunner *runner = runTask(tr("Creating %1").arg(QFileInfo(archive).fileName()),
                                           command.arguments, folder, input, command.program, sevenZipStyle);
    if (!runner)
        return;
    if (list)
        list.release()->setParent(runner);
    if (tarFolder) {
        connect(runner, &launcher::TaskRunner::finished, this,
                [tarFolder](const launcher::TaskResult &) { tarFolder->remove(); });
    }
    if (!core::sevenZipWrites(options.type) && !pea) {
        // Stopped or failed, zstd and brotli leave a cut-off file that
        // looks whole, zpaq one that is not. The name was free: nothing
        // else is lost.
        connect(runner, &launcher::TaskRunner::finished, this,
                [archive](const launcher::TaskResult &result) {
                    if (!result.completed())
                        QFile::remove(archive);
                });
    }
    if (ticket) {
        closeWhenDone(runner, ticket);
        connect(runner, &launcher::TaskRunner::finished, this,
                [ticket](const launcher::TaskResult &result) { ticket->done = result.succeeded(); });
    }
    selectWhenDone(runner, folder, created);
}

void MainWindow::selectWhenDone(launcher::TaskRunner *runner, const QString &folder, const QString &name)
{
    connect(runner, &launcher::TaskRunner::finished, this,
            [this, folder, name](const launcher::TaskResult &result) {
                if (!result.completed() || location() != core::diskLocation(folder))
                    return;
                // Selected now, or once the list shows it.
                m_pendingSelect = name;
                if (selectByName(name))
                    m_pendingSelect.clear();
            });
}

void MainWindow::selectSoon(const QString &name)
{
    // Selected now, or once the list shows it.
    m_pendingSelect = name;
    if (selectByName(name))
        m_pendingSelect.clear();
}

void MainWindow::renameItem()
{
    const QStringList items = selectedDiskItems();
    if (items.size() != 1)
        return;
    const QString item = items.first();
    const QFileInfo info(item);
    const QString folder = info.absolutePath();
    InputDialog dialog(tr("Rename"), tr("New name for %1:").arg(info.fileName()), info.fileName(), this);
    // A link to a folder is named as a folder, as PeaZip's.
    dialog.setRenameTools(folder, info.isDir());
    if (dialog.exec() != QDialog::Accepted || dialog.text() == info.fileName())
        return;
    const QString target = QDir(folder).filePath(dialog.text());
    int error = 0;
    switch (core::renameWithoutReplacing(item, target, &error)) {
    case core::RenameResult::Done:
        selectSoon(dialog.text());
        return;
    case core::RenameResult::Exists:
        QMessageBox::warning(this, tr("Rename"), tr("%1 exists already: choose another name.").arg(dialog.text()));
        return;
    case core::RenameResult::Failed:
        QMessageBox::warning(this, tr("Rename"),
                             tr("%1 could not be renamed: %2")
                                 .arg(info.fileName(), QString::fromLocal8Bit(std::strerror(error))));
        return;
    }
}

void MainWindow::newFolder()
{
    const core::Location here = location();
    if (here.isInArchive() || m_view->model() != m_diskModel)
        return;
    InputDialog dialog(tr("New folder"), tr("Name of the new folder:"), tr("New folder"), this);
    if (dialog.exec() != QDialog::Accepted || location() != here)
        return;
    const QString path = QDir(here.folder).filePath(dialog.text());
    // mkdir(2) fails on any existing name: nothing is replaced.
    if (::mkdir(QFile::encodeName(path).constData(), 0777) != 0) {
        const int error = errno;
        QMessageBox::warning(this, tr("New folder"),
                             error == EEXIST ? tr("%1 exists already: choose another name.").arg(dialog.text())
                                             : tr("%1 could not be made: %2")
                                                   .arg(dialog.text(), QString::fromLocal8Bit(std::strerror(error))));
        return;
    }
    selectSoon(dialog.text());
}

QStringList MainWindow::selectedDiskItems() const
{
    QStringList items;
    if (location().isInArchive() || m_view->model() != m_diskModel || !m_view->selectionModel())
        return items;
    const QModelIndexList rows = m_view->selectionModel()->selectedRows();
    for (const QModelIndex &row : rows) {
        if (row.parent() == m_view->rootIndex())
            items << m_diskModel->filePath(row);
    }
    items.sort();
    return items;
}

QString MainWindow::selectedDiskFile() const
{
    const QStringList items = selectedDiskItems();
    if (items.size() != 1 || !QFileInfo(items.first()).isFile())
        return QString();
    return items.first();
}

bool MainWindow::spillToListFile(QStringList &arguments, const QStringList &paths, bool sevenZip,
                                 std::unique_ptr<QTemporaryFile> &list)
{
    if (!core::commandLineTooLong(arguments))
        return true;
    if (sevenZip) {
        const auto changed = std::find_if_not(paths.cbegin(), paths.cend(), core::sevenZipListKeeps);
        if (changed != paths.cend()) {
            QMessageBox::warning(this, core::applicationName(),
                                 tr("Too many items for one command, and the name of %1 starts or ends with a "
                                    "space, a tab or a quote, which 7-Zip's list of them would drop. Choose fewer "
                                    "at a time.")
                                     .arg(*changed));
            return false;
        }
    }
    const std::optional<QByteArray> contents = core::listFileContents(paths);
    list = std::make_unique<QTemporaryFile>(QDir::tempPath() + QStringLiteral("/ceazip-list-XXXXXX"));
    if (!contents || !list->open() || list->write(*contents) != contents->size() || !list->flush()) {
        list.reset();
        QMessageBox::warning(this, core::applicationName(),
                             contents ? tr("Too many items for one command, and no list of them could be written.")
                                      : tr("Too many items for one command, and one has a line break in its name, "
                                           "which a list of them cannot hold. Choose fewer at a time."));
        return false;
    }
    list->close();
    arguments = sevenZip ? core::sevenZipWithListFile(arguments, list->fileName())
                         : core::peaWithListFile(arguments, list->fileName());
    return true;
}

void MainWindow::checksumFiles()
{
    const QStringList items = selectedDiskItems();
    if (items.isEmpty())
        return;
    const QString program = peaProgram();
    if (program.isEmpty())
        return;
    const QString title = items.size() == 1 ? tr("Checksums of %1").arg(QFileInfo(items.first()).fileName())
                                            : tr("Checksums of %n item(s)", nullptr, int(items.size()));
    QStringList arguments = core::peaCheckArguments(items);
    std::unique_ptr<QTemporaryFile> list;
    if (!spillToListFile(arguments, items, false, list))
        return;
    launcher::TaskRunner *runner =
        runTask(title, arguments, QFileInfo(items.first()).absolutePath(), QByteArray(), program, true);
    if (!runner)
        return;
    if (list)
        list.release()->setParent(runner);
    // Done, PeaZip's report shows the checksums; a failure stays in the
    // task's window.
    if (auto *dialog = qobject_cast<TaskDialog *>(runner->parent()))
        dialog->setCloseWhenSucceeded(true);
    const QString folder = QFileInfo(items.first()).absolutePath();
    connect(runner, &launcher::TaskRunner::finished, this, [this, title, folder](const launcher::TaskResult &result) {
        // Exit code 1: done, but some files could not be read; the others'
        // checksums are still worth the report, those failures in its
        // notes. The task's window stays for anything else.
        const bool partly = result.started && !result.crashed && !result.stopped && result.exitCode == 1;
        if (!result.succeeded() && !partly)
            return;
        const core::ChecksumReport parsed = core::parseChecksumOutput(result.output);
        if (parsed.rows.isEmpty())
            return;
        auto *report = new ReportDialog(title, parsed, folder, this);
        report->setAttribute(Qt::WA_DeleteOnClose);
        report->open();
    });
}

void MainWindow::openPasswordManager()
{
    // Beside the settings, as PeaZip keeps "pm" in its configuration folder.
    PasswordManagerDialog dialog(QFileInfo(m_settings.fileName()).absolutePath() + QStringLiteral("/pm"), this);
    dialog.exec();
    // Offered by the password prompt for the rest of the session.
    if (const std::optional<QList<pea::PasswordEntry>> entries = dialog.entries())
        m_savedPasswords = *entries;
}

void MainWindow::editFilters()
{
    FiltersDialog dialog(m_settings.filters(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_settings.setFilters(dialog.filters());
    m_settings.sync();
    m_filtersMarker->setVisible(dialog.filters().active());
    applyLayout();
}

void MainWindow::webSearch()
{
    // websearch_sel(): the current item's name.
    const QModelIndex current = m_view->currentIndex();
    const QString name = current.isValid() ? current.siblingAtColumn(0).data().toString() : QString();
    WebSearchDialog dialog(QFileInfo(name).fileName(), m_webEngines, m_webSeveral, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_webEngines = dialog.engines();
    m_webSeveral = dialog.several();
    const QList<QUrl> urls = dialog.urls();
    for (const QUrl &url : urls)
        QDesktopServices::openUrl(url);
}

QStringList MainWindow::selectedImages() const
{
    QStringList images;
    const QStringList items = selectedDiskItems();
    for (const QString &item : items) {
        if (isEditableImage(item) && QFileInfo(item).isFile())
            images << item;
    }
    return images;
}

QString MainWindow::firstImageToView() const
{
    // The current item when it is one, else the first selected image.
    if (location().isInArchive() || m_view->model() != m_diskModel)
        return QString();
    const QModelIndex current = m_view->currentIndex();
    if (current.isValid() && current.parent() == m_view->rootIndex()) {
        const QString path = m_diskModel->filePath(current.siblingAtColumn(0));
        if (isEditableImage(path) && QFileInfo(path).isFile())
            return path;
    }
    const QStringList images = selectedImages();
    return images.isEmpty() ? QString() : images.first();
}

void MainWindow::viewImages()
{
    const QString first = firstImageToView();
    if (first.isEmpty())
        return;
    // The folder's images, in the list's order.
    QStringList images;
    const QModelIndex root = m_view->rootIndex();
    for (int row = 0; row < m_diskModel->rowCount(root); ++row) {
        const QString path = m_diskModel->filePath(m_diskModel->index(row, 0, root));
        if (isEditableImage(path) && QFileInfo(path).isFile())
            images << path;
    }
    auto *viewer = new ImageViewer(images, std::max<int>(0, int(images.indexOf(first))), this);
    viewer->setAttribute(Qt::WA_DeleteOnClose);
    viewer->show();
}

void MainWindow::resizeImages()
{
    const QStringList images = selectedImages();
    if (images.isEmpty())
        return;
    // do_resize: the first image's size, for the aspect ratio.
    ImageResizeDialog dialog(imageSize(images.first()), m_lastResize, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_lastResize = dialog.job();
    transformImages(tr("Resize and convert"), m_lastResize);
}

void MainWindow::cropImages()
{
    if (selectedImages().isEmpty())
        return;
    ImageCropDialog dialog(m_lastCrop, m_lastCropPercent, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_lastCrop = dialog.crop();
    m_lastCropPercent = dialog.percent();
    ImageJob job;
    job.crop = m_lastCrop;
    job.cropPercent = m_lastCropPercent;
    transformImages(tr("Crop"), job);
}

void MainWindow::transformImages(const QString &what, ImageJob job)
{
    const QStringList images = selectedImages();
    if (images.isEmpty())
        return;
    QStringList names;
    for (const QString &image : images)
        names << QFileInfo(image).fileName();
    const QString shown = names.size() > 5 ? names.mid(0, 5).join(QLatin1Char('\n')) + QStringLiteral("\n...")
                                           : names.join(QLatin1Char('\n'));
    // As PeaZip: replace the originals (Yes), or write new files beside
    // them (No). Converting always writes new files.
    if (job.format == ImageFormat::Keep) {
        const auto answer = QMessageBox::question(
            this, what,
            tr("%1: %n image(s). Replace the originals? (No writes new files beside them.) Their metadata (EXIF: "
               "date taken, place, camera) is not kept, and JPEG images lose a little quality.\n\n%2",
               nullptr, int(images.size()))
                .arg(what, shown),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::No);
        if (answer == QMessageBox::Cancel)
            return;
        job.replace = answer == QMessageBox::Yes;
    }
    QProgressDialog progress(what, tr("Stop"), 0, int(images.size()), this);
    plainLabelFor(&progress); // It shows the images' names.
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(500);
    QStringList errors;
    for (int i = 0; i < images.size(); ++i) {
        if (progress.wasCanceled())
            break;
        progress.setLabelText(tr("%1 (%2 of %3): %4").arg(what).arg(i + 1).arg(images.size()).arg(names.at(i)));
        progress.setValue(i);
        QString error;
        if (runImageJob(images.at(i), job, &error).isEmpty())
            errors << error;
    }
    progress.setValue(int(images.size()));
    if (!errors.isEmpty()) {
        // The first ten, and how many more.
        QStringList shownErrors = errors.mid(0, 10);
        if (errors.size() > 10)
            shownErrors << tr("... and %n more.", nullptr, int(errors.size() - 10));
        QMessageBox::warning(this, what, shownErrors.join(QLatin1Char('\n')));
    }
}

void MainWindow::secureDelete()
{
    const QStringList items = selectedDiskItems();
    if (items.isEmpty())
        return;
    const QString program = peaProgram();
    if (program.isEmpty())
        return;
    SecureDeleteDialog dialog(items, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString title = items.size() == 1 ? tr("Deleting %1").arg(QFileInfo(items.first()).fileName())
                                            : tr("Deleting %n item(s)", nullptr, int(items.size()));
    QStringList arguments = core::peaWipeArguments(dialog.level(), items);
    std::unique_ptr<QTemporaryFile> list;
    if (!spillToListFile(arguments, items, false, list))
        return;
    launcher::TaskRunner *runner =
        runTask(title, arguments, QFileInfo(items.first()).absolutePath(), QByteArray(), program, true);
    if (runner && list)
        list.release()->setParent(runner);
}

void MainWindow::compareFiles()
{
    const QStringList items = selectedDiskItems();
    if (items.size() != 2)
        return;
    const QString program = peaProgram();
    if (program.isEmpty())
        return;
    runTask(tr("Comparing %1 and %2").arg(QFileInfo(items.at(0)).fileName(), QFileInfo(items.at(1)).fileName()),
            core::peaCompareArguments(items.at(0), items.at(1)), QFileInfo(items.at(0)).absolutePath(), QByteArray(),
            program, true);
}

void MainWindow::splitFile()
{
    const QString file = selectedDiskFile();
    if (file.isEmpty())
        return;
    const QString program = peaProgram();
    if (program.isEmpty())
        return;
    const qint64 size = QFileInfo(file).size();
    SplitFileDialog dialog(file, size, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const qint64 volumeSize = dialog.volumeSize();
    const qint64 count = volumeSize > 0 ? std::max<qint64>(1, (size + volumeSize - 1) / volumeSize) : 1;
    const QString base = core::freeSplitBase(file, count, [](const QString &path) { return QFileInfo::exists(path); });
    const QString folder = QFileInfo(file).absolutePath();
    launcher::TaskRunner *runner =
        runTask(tr("Splitting %1").arg(QFileInfo(file).fileName()),
                core::peaSplitArguments(file, base, volumeSize, dialog.check()), folder, QByteArray(), program, true);
    if (runner)
        selectWhenDone(runner, folder, QFileInfo(base).fileName() + QStringLiteral(".001"));
}

void MainWindow::joinFiles()
{
    const QString first = selectedDiskFile();
    if (!core::isFirstRawVolume(first))
        return;
    const QString program = peaProgram();
    if (program.isEmpty())
        return;
    const QString output = core::joinOutput(first, [](const QString &path) { return QFileInfo::exists(path); });
    const QString folder = QFileInfo(output).absolutePath();
    launcher::TaskRunner *runner = runTask(tr("Joining %1").arg(QFileInfo(output).fileName()),
                                           core::peaJoinArguments(first, output), folder, QByteArray(), program, true);
    if (runner)
        selectWhenDone(runner, folder, QFileInfo(output).fileName());
}

QList<core::SelectItem> MainWindow::listedItems() const
{
    QList<core::SelectItem> items;
    const QAbstractItemModel *model = m_view->model();
    const QModelIndex root = m_view->rootIndex();
    for (int row = 0; row < model->rowCount(root); ++row) {
        const QModelIndex index = model->index(row, 0, root);
        core::SelectItem item;
        if (model == m_proxy) {
            const core::ArchiveEntry &entry = m_model->entry(m_proxy->mapToSource(index).row());
            item.name = entry.name;
            item.folder = entry.isFolder;
            item.type = entry.isFolder ? QStringLiteral("/") : entry.extension.toLower();
            item.size = entry.size;
            item.packed = entry.packedSize;
            item.modified = entry.modified.left(19);
            item.attributes = entry.attributes;
        } else {
            const QFileInfo info = m_diskModel->fileInfo(index);
            item.name = info.fileName();
            item.folder = info.isDir();
            item.type = item.folder ? QStringLiteral("/") : QLatin1Char('.') + info.suffix().toLower();
            if (!item.folder)
                item.size = quint64(info.size());
            item.modified = info.lastModified().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"));
            item.attributes = QString::number(int(info.permissions()), 16) + (info.isSymLink() ? QStringLiteral("l") : QString());
        }
        items << item;
    }
    return items;
}

void MainWindow::applySelection(const QList<bool> &selected)
{
    const QAbstractItemModel *model = m_view->model();
    const QModelIndex root = m_view->rootIndex();
    // One range a run of rows: one a row makes selecting thousands slow.
    QItemSelection selection;
    const int rows = model->rowCount(root);
    const QList<std::pair<int, int>> runs = core::selectionRuns(selected.mid(0, rows));
    for (const auto &[first, last] : runs)
        selection.select(model->index(first, 0, root), model->index(last, model->columnCount(root) - 1, root));
    m_view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
}

QList<bool> MainWindow::selectedRows() const
{
    const QModelIndex root = m_view->rootIndex();
    QList<bool> selected(m_view->model()->rowCount(root), false);
    const QModelIndexList rows = m_view->selectionModel()->selectedRows();
    for (const QModelIndex &index : rows) {
        if (index.parent() == root && index.row() < selected.size())
            selected[index.row()] = true;
    }
    return selected;
}

void MainWindow::invertSelection()
{
    QList<bool> selected = selectedRows();
    for (bool &one : selected)
        one = !one;
    applySelection(selected);
}

void MainWindow::selectLike()
{
    SelectDialog dialog(m_view->model() == m_proxy, m_selectByIndex, m_selectModeIndex, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_selectByIndex = dialog.byIndex();
    m_selectModeIndex = dialog.modeIndex();
    switch (dialog.choice()) {
    case SelectDialog::Choice::All:
        m_view->selectAll();
        return;
    case SelectDialog::Choice::Invert:
        invertSelection();
        return;
    case SelectDialog::Choice::By:
        break;
    }
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid() || current.parent() != m_view->rootIndex()) {
        statusBar()->showMessage(tr("Select an item first: the others are compared with it."));
        return;
    }
    applySelection(core::selectBy(listedItems(), current.row(), dialog.by(), dialog.mode(), selectedRows(),
                                  QDateTime::currentDateTime(), dialog.sizeOf()));
}

void MainWindow::copyPaths()
{
    // The selected rows, in the list's order.
    QModelIndexList rows = m_view->selectionModel() ? m_view->selectionModel()->selectedRows() : QModelIndexList();
    std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) { return a.row() < b.row(); });
    QList<core::PathItem> items;
    for (const QModelIndex &row : std::as_const(rows)) {
        if (row.parent() != m_view->rootIndex())
            continue;
        if (m_view->model() == m_proxy) {
            const core::ArchiveEntry &entry = m_model->entry(m_proxy->mapToSource(row).row());
            items.append({entry.path, entry.isFolder});
        } else if (m_view->model() == m_diskModel) {
            const QFileInfo info = m_diskModel->fileInfo(row);
            items.append({info.absoluteFilePath(), info.isDir()});
        }
    }
    PathsDialog dialog(core::pathsToCopy(m_address->text(), location().isInArchive(), items), this);
    dialog.exec();
}

QStringList MainWindow::selectedPaths(bool allSpellings) const
{
    QStringList paths;
    if (m_view->model() != m_proxy)
        return paths;
    const QModelIndexList rows = m_view->selectionModel()->selectedRows();
    for (const QModelIndex &row : rows) {
        if (allSpellings)
            paths << row.data(ArchiveModel::SpellingsRole).toStringList();
        else
            paths << row.data(ArchiveModel::PathRole).toString();
    }
    return paths;
}

void MainWindow::chooseArchive()
{
    const core::Location here = location();
    const QString start = here.isInArchive() ? QFileInfo(here.archive).absolutePath() : here.folder;
    // The archive filter lists some 240 patterns; show only its name.
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open archive"), start, openArchiveFilters().join(QStringLiteral(";;")), nullptr,
        QFileDialog::HideNameFilterDetails);
    if (!path.isEmpty())
        openArchive(path);
}

void MainWindow::chooseExtractFolder(bool selectedOnly)
{
    if (archivePath().isEmpty())
        return;
    // Not into the temporary folder of a file opened from an archive:
    // it goes when CeaZip closes.
    const QString archive = archivePath();
    const bool opened = m_openedFiles && archive.startsWith(m_openedFiles->path() + QLatin1Char('/'));
    const QString folder = QFileDialog::getExistingDirectory(
        this, tr("Extract to"), opened ? QDir::homePath() : QFileInfo(archive).absolutePath());
    if (!folder.isEmpty())
        extractArchive(folder, selectedOnly);
}

void MainWindow::createActions()
{
    m_openAction = new QAction(QIcon::fromTheme(QStringLiteral("document-open")),
                               tr("&Open archive..."), this);
    m_openAction->setShortcut(QKeySequence::Open);
    connect(m_openAction, &QAction::triggered, this, &MainWindow::chooseArchive);

    // setcomment, for zip archives (PeaZip's rar comments need rar).
    m_commentAction = new QAction(tr("&Comment..."), this);
    m_commentAction->setObjectName(QStringLiteral("comment"));
    connect(m_commentAction, &QAction::triggered, this, &MainWindow::editComment);
    // readcomment's LabelComment.
    m_commentMarker = new QLabel(tr("Comment"), this);
    m_commentMarker->setObjectName(QStringLiteral("commentMarker"));
    m_commentMarker->setVisible(false);
    statusBar()->addPermanentWidget(m_commentMarker);

    m_testAction = new QAction(QIcon::fromTheme(QStringLiteral("dialog-ok-apply")), tr("&Test"),
                               this);
    m_testAction->setObjectName(QStringLiteral("test"));
    m_testAction->setShortcut(QKeySequence(tr("Ctrl+T")));
    connect(m_testAction, &QAction::triggered, this, &MainWindow::testArchive);

    m_extractAction = new QAction(QIcon::fromTheme(QStringLiteral("archive-extract")),
                                  tr("&Extract..."), this);
    m_extractAction->setObjectName(QStringLiteral("extract"));
    m_extractAction->setShortcut(QKeySequence(tr("Ctrl+E")));
    connect(m_extractAction, &QAction::triggered, this, [this]() { chooseExtractFolder(false); });

    // PeaZip's text.
    m_addAction = new QAction(QIcon::fromTheme(QStringLiteral("archive-insert")),
                              tr("Add to archive"), this);
    m_addAction->setObjectName(QStringLiteral("addToArchive"));
    m_addAction->setShortcut(QKeySequence::New);
    connect(m_addAction, &QAction::triggered, this, &MainWindow::createArchive);

    // PeaZip's file tools: pea RFS and RFJ.
    m_splitAction = new QAction(tr("&Split file..."), this);
    m_splitAction->setObjectName(QStringLiteral("splitFile"));
    connect(m_splitAction, &QAction::triggered, this, &MainWindow::splitFile);
    m_joinAction = new QAction(tr("&Join files"), this);
    m_joinAction->setObjectName(QStringLiteral("joinFiles"));
    connect(m_joinAction, &QAction::triggered, this, &MainWindow::joinFiles);

    // pea CHECK and COMPARE.
    m_checksumsAction = new QAction(tr("&Checksums and hashes"), this);
    m_checksumsAction->setObjectName(QStringLiteral("checksums"));
    connect(m_checksumsAction, &QAction::triggered, this, &MainWindow::checksumFiles);
    m_compareAction = new QAction(tr("C&ompare files"), this);
    m_compareAction->setObjectName(QStringLiteral("compareFiles"));
    connect(m_compareAction, &QAction::triggered, this, &MainWindow::compareFiles);

    // pea WIPE.
    m_secureDeleteAction = new QAction(QIcon::fromTheme(QStringLiteral("edit-delete")), tr("Secure &delete..."), this);
    m_secureDeleteAction->setObjectName(QStringLiteral("secureDelete"));
    connect(m_secureDeleteAction, &QAction::triggered, this, &MainWindow::secureDelete);

    m_selectAllAction = new QAction(tr("Select &all"), this);
    m_selectAllAction->setObjectName(QStringLiteral("selectAll"));
    m_selectAllAction->setShortcut(QKeySequence::SelectAll);
    connect(m_selectAllAction, &QAction::triggered, m_view, &QTreeView::selectAll);
    m_invertSelectionAction = new QAction(tr("&Invert selection"), this);
    m_invertSelectionAction->setObjectName(QStringLiteral("invertSelection"));
    connect(m_invertSelectionAction, &QAction::triggered, this, &MainWindow::invertSelection);
    // unitselect.
    m_selectAction = new QAction(tr("&Select..."), this);
    m_selectAction->setObjectName(QStringLiteral("select"));
    connect(m_selectAction, &QAction::triggered, this, &MainWindow::selectLike);

        // unitpm.
    m_passwordManagerAction = new QAction(QIcon::fromTheme(QStringLiteral("dialog-password")),
                                          tr("&Password manager..."), this);
    m_passwordManagerAction->setObjectName(QStringLiteral("passwordManager"));
    connect(m_passwordManagerAction, &QAction::triggered, this, &MainWindow::openPasswordManager);

    m_extractSelectedAction = new QAction(tr("Extract &selected..."), this);
    m_extractSelectedAction->setShortcut(QKeySequence(tr("Ctrl+Shift+E")));
    connect(m_extractSelectedAction, &QAction::triggered, this,
            [this]() { chooseExtractFolder(true); });

    // PeaZip's texts: "Back", "Forward", "Up".
    m_backAction = new QAction(QIcon::fromTheme(QStringLiteral("go-previous")), tr("Back"), this);
    m_backAction->setObjectName(QStringLiteral("back"));
    m_backAction->setShortcut(QKeySequence::Back);
    connect(m_backAction, &QAction::triggered, this, &MainWindow::goBack);

    m_forwardAction = new QAction(QIcon::fromTheme(QStringLiteral("go-next")), tr("Forward"), this);
    m_forwardAction->setObjectName(QStringLiteral("forward"));
    m_forwardAction->setShortcut(QKeySequence::Forward);
    connect(m_forwardAction, &QAction::triggered, this, &MainWindow::goForward);

    m_upAction = new QAction(QIcon::fromTheme(QStringLiteral("go-up")), tr("Up"), this);
    m_upAction->setObjectName(QStringLiteral("up"));
    m_upAction->setShortcut(QKeySequence(tr("Alt+Up")));
    connect(m_upAction, &QAction::triggered, this, &MainWindow::goUp);

    // PeaZip's texts and key (F6) for the flat view.
    m_flatAction = new QAction(QIcon::fromTheme(QStringLiteral("view-list-details")),
                               tr("Flat view"), this);
    m_flatAction->setObjectName(QStringLiteral("flatView"));
    m_flatAction->setToolTip(tr("Toggle browse / flat view (show all)"));
    m_flatAction->setShortcut(QKeySequence(Qt::Key_F6));
    m_flatAction->setCheckable(true);
    m_flatAction->setChecked(m_settings.archiveView() == core::ArchiveView::Flat);
    connect(m_flatAction, &QAction::toggled, this, &MainWindow::setFlatView);

    m_refreshAction = new QAction(QIcon::fromTheme(QStringLiteral("view-refresh")), tr("Refresh"),
                                  this);
    m_refreshAction->setObjectName(QStringLiteral("refresh"));
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    connect(m_refreshAction, &QAction::triggered, this, &MainWindow::refresh);

    // unitadvf, and its mark (PeaZip's madvfilters).
    m_filtersAction = new QAction(tr("Advanced &filters..."), this);
    m_filtersAction->setObjectName(QStringLiteral("filters"));
    connect(m_filtersAction, &QAction::triggered, this, &MainWindow::editFilters);
    m_filtersMarker = new QLabel(tr("Filters on"), this);
    m_filtersMarker->setObjectName(QStringLiteral("filtersMarker"));
    m_filtersMarker->setToolTip(tr("Advanced filters apply to adding and extracting (Options menu)."));
    statusBar()->addPermanentWidget(m_filtersMarker);
    m_filtersMarker->setVisible(m_settings.filters().active());
    // unitweb.
    m_keyToolsAction = new QAction(tr("&Keyfiles and passwords..."), this);
    m_keyToolsAction->setObjectName(QStringLiteral("keyTools"));
    connect(m_keyToolsAction, &QAction::triggered, this, [this]() {
        KeyToolsDialog dialog(this);
        dialog.exec();
    });

    m_copyPathsAction = new QAction(tr("Copy &paths..."), this);
    m_copyPathsAction->setObjectName(QStringLiteral("copyPaths"));
    m_copyPathsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    connect(m_copyPathsAction, &QAction::triggered, this, &MainWindow::copyPaths);

    m_webSearchAction = new QAction(tr("Search the &web..."), this);
    m_webSearchAction->setObjectName(QStringLiteral("webSearch"));
    m_webSearchAction->setToolTip(tr("Search the web for the current item's name"));
    connect(m_webSearchAction, &QAction::triggered, this, &MainWindow::webSearch);

    // pInputQuery and unitinput, for the disk.
    m_renameAction = new QAction(tr("&Rename..."), this);
    m_renameAction->setObjectName(QStringLiteral("rename"));
    m_renameAction->setShortcut(Qt::Key_F2);
    connect(m_renameAction, &QAction::triggered, this, &MainWindow::renameItem);
    m_newFolderAction = new QAction(tr("&New folder..."), this);
    m_newFolderAction->setObjectName(QStringLiteral("newFolder"));
    m_newFolderAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    connect(m_newFolderAction, &QAction::triggered, this, &MainWindow::newFolder);

    // PeaZip's image tools (frombrowser_imgrotate, do_resize, crop).
    const auto imageAction = [this](const QString &text, const char *name) {
        auto *created = new QAction(text, this);
        created->setObjectName(QLatin1String(name));
        return created;
    };
    m_rotateLeftAction = imageAction(tr("Rotate &left"), "rotateLeft");
    m_rotateRightAction = imageAction(tr("Rotate &right"), "rotateRight");
    m_rotateHalfAction = imageAction(tr("Rotate &180°"), "rotateHalf");
    m_flipAction = imageAction(tr("&Flip (upside down)"), "flip");
    m_mirrorAction = imageAction(tr("&Mirror (left to right)"), "mirror");
    m_resizeImagesAction = imageAction(tr("Resize and &convert..."), "resizeImages");
    m_cropImagesAction = imageAction(tr("&Crop..."), "cropImages");
    m_viewImagesAction = imageAction(tr("&View..."), "viewImages");
    const QList<std::pair<QAction *, Turn>> turns = {{m_rotateLeftAction, Turn::Left},
                                                     {m_rotateRightAction, Turn::Right},
                                                     {m_rotateHalfAction, Turn::Half},
                                                     {m_flipAction, Turn::Flip},
                                                     {m_mirrorAction, Turn::Mirror}};
    for (const auto &entry : turns) {
        QAction *turnAction = entry.first;
        const Turn turn = entry.second;
        connect(turnAction, &QAction::triggered, this, [this, turn, turnAction]() {
            ImageJob job;
            job.turn = turn;
            transformImages(turnAction->text().remove(QLatin1Char('&')), job);
        });
    }
    connect(m_resizeImagesAction, &QAction::triggered, this, &MainWindow::resizeImages);
    connect(m_cropImagesAction, &QAction::triggered, this, &MainWindow::cropImages);
    connect(m_viewImagesAction, &QAction::triggered, this, &MainWindow::viewImages);

    m_browsePackagesAction = new QAction(
        tr("Browse non-canonical archive types (containers, disk images, installers,...)"), this);
    m_browsePackagesAction->setObjectName(QStringLiteral("browsePackages"));
    m_browsePackagesAction->setCheckable(true);
    m_browsePackagesAction->setChecked(m_settings.browsePackages());
    connect(m_browsePackagesAction, &QAction::toggled, this, [this](bool browse) {
        m_settings.setBrowsePackages(browse);
        m_settings.sync();
    });
}

QWidget *MainWindow::createNavigationBar()
{
    auto *bar = new QToolBar(this);
    m_navigationBar = bar;
    bar->setObjectName(QStringLiteral("navigationBar"));
    bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    bar->addAction(m_backAction);
    bar->addAction(m_forwardAction);
    bar->addAction(m_upAction);
    bar->addAction(m_refreshAction);
    bar->addWidget(m_address);
    bar->addAction(m_flatAction);
    return bar;
}

QWidget *MainWindow::createSidePanel()
{
    auto *panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("sidePanel"));
    m_sidePanel = panel;
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);

    // PeaZip's side bar groups, in its order; Filesystem first shown.
    m_sideSelector->setObjectName(QStringLiteral("sidePanelSelector"));
    m_sideSelector->addItems({tr("Bookmarks"), tr("Filesystem"), tr("History")});
    layout->addWidget(m_sideSelector);
    m_sidePages = new QStackedWidget(panel);
    layout->addWidget(m_sidePages);

    m_treeModel->setReadOnly(true);
    m_treeModel->setFilter(QDir::Dirs | QDir::NoDotAndDotDot);
    m_treeModel->setRootPath(QStringLiteral("/"));
    m_tree->setObjectName(QStringLiteral("folderTree"));
    m_tree->setModel(m_treeModel);
    m_tree->setHeaderHidden(true);
    for (int column = 1; column < m_treeModel->columnCount(); ++column)
        m_tree->hideColumn(column);
    auto openFolder = [this](const QModelIndex &index) {
        if (index.isValid())
            go(core::diskLocation(m_treeModel->filePath(index)), Move::Visit);
    };
    connect(m_tree, &QTreeView::clicked, this, openFolder);
    connect(m_tree, &QTreeView::activated, this, openFolder);

    m_sidePages->addWidget(createBookmarkList());
    m_sidePages->addWidget(m_tree);
    m_sidePages->addWidget(createHistoryList());
    connect(m_sideSelector, &QComboBox::currentIndexChanged, m_sidePages,
            &QStackedWidget::setCurrentIndex);
    m_sideSelector->setCurrentIndex(1);
    m_sidePages->setCurrentIndex(1);
    return panel;
}

void MainWindow::createMenus()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_openAction);
    fileMenu->addAction(m_addAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_newFolderAction);
    fileMenu->addAction(m_renameAction);
    fileMenu->addSeparator();
    // Through closing, which offers changed files opened from archives.
    QAction *quitAction = fileMenu->addAction(tr("&Quit"), this, &QWidget::close);
    quitAction->setShortcut(QKeySequence::Quit);
    quitAction->setMenuRole(QAction::QuitRole);

    QMenu *editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_selectAllAction);
    editMenu->addAction(m_invertSelectionAction);
    editMenu->addAction(m_selectAction);
    editMenu->addSeparator();
    editMenu->addAction(m_copyPathsAction);

    createViewMenu(menuBar()->addMenu(tr("&View")));

    QMenu *goMenu = menuBar()->addMenu(tr("&Go"));
    goMenu->addAction(m_backAction);
    goMenu->addAction(m_forwardAction);
    goMenu->addAction(m_upAction);
    goMenu->addAction(m_refreshAction);
    goMenu->addSeparator();
    goMenu->addAction(m_flatAction);
    goMenu->addSeparator();
    goMenu->addAction(m_clearHistoryAction);

    m_bookmarksMenu = menuBar()->addMenu(tr("&Bookmarks"));
    m_bookmarksMenu->setObjectName(QStringLiteral("bookmarksMenu"));
    connect(m_bookmarksMenu, &QMenu::aboutToShow, this, &MainWindow::fillBookmarksMenu);

    QMenu *archiveMenu = menuBar()->addMenu(tr("&Archive"));
    archiveMenu->addAction(m_testAction);
    archiveMenu->addAction(m_extractAction);
    archiveMenu->addAction(m_extractSelectedAction);
    archiveMenu->addSeparator();
    archiveMenu->addAction(m_commentAction);

    QMenu *toolsMenu = menuBar()->addMenu(tr("&Tools"));
    toolsMenu->addAction(m_splitAction);
    toolsMenu->addAction(m_joinAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_checksumsAction);
    toolsMenu->addAction(m_compareAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_secureDeleteAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_passwordManagerAction);
    toolsMenu->addAction(m_keyToolsAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_webSearchAction);
    QMenu *imagesMenu = toolsMenu->addMenu(tr("&Images"));
    imagesMenu->addAction(m_viewImagesAction);
    imagesMenu->addSeparator();
    imagesMenu->addAction(m_rotateLeftAction);
    imagesMenu->addAction(m_rotateRightAction);
    imagesMenu->addAction(m_rotateHalfAction);
    imagesMenu->addAction(m_flipAction);
    imagesMenu->addAction(m_mirrorAction);
    imagesMenu->addSeparator();
    imagesMenu->addAction(m_resizeImagesAction);
    imagesMenu->addAction(m_cropImagesAction);

    QMenu *optionsMenu = menuBar()->addMenu(tr("&Options"));
    optionsMenu->addAction(m_browsePackagesAction);
    optionsMenu->addAction(m_saveHistoryAction);
    optionsMenu->addAction(m_filtersAction);
    createLanguageMenu(optionsMenu->addMenu(tr("&Language")));
    createThemeMenu(optionsMenu->addMenu(tr("&Theme")));
    optionsMenu->addSeparator();
    QAction *settingsAction = optionsMenu->addAction(tr("&Settings..."), this, &MainWindow::openSettings);
    settingsAction->setObjectName(QStringLiteral("settings"));
    // Ctrl+, everywhere; the desktop's Preferences key too where it has one.
    QList<QKeySequence> settingsKeys{QKeySequence(Qt::CTRL | Qt::Key_Comma)};
    for (const QKeySequence &key : QKeySequence::keyBindings(QKeySequence::Preferences)) {
        if (!settingsKeys.contains(key))
            settingsKeys << key;
    }
    settingsAction->setShortcuts(settingsKeys);
    settingsAction->setMenuRole(QAction::PreferencesRole);

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction *aboutAction = helpMenu->addAction(tr("&About CeaZip"), this, &MainWindow::showAbout);
    aboutAction->setMenuRole(QAction::AboutRole);
    QAction *aboutQtAction = helpMenu->addAction(tr("About &Qt"), this, [this]() {
        const RichTextAllowed allow; // Qt's own HTML.
        QMessageBox::aboutQt(this);
    });
    aboutQtAction->setMenuRole(QAction::AboutQtRole);
}

void MainWindow::createViewMenu(QMenu *menu)
{
    const core::Layout layout = m_settings.layout();
    const auto add = [this, menu](const QString &text, const char *name, bool shown) {
        QAction *action = menu->addAction(text);
        action->setObjectName(QLatin1String(name));
        action->setCheckable(true);
        action->setChecked(shown);
        connect(action, &QAction::toggled, this, [this]() {
            core::Layout now;
            now.toolBar = m_showToolBarAction->isChecked();
            now.navigationBar = m_showNavigationBarAction->isChecked();
            now.sidePanel = m_showSidePanelAction->isChecked();
            now.statusBar = m_showStatusBarAction->isChecked();
            m_settings.setLayout(now);
            m_settings.sync();
            applyLayout();
        });
        return action;
    };
    m_showToolBarAction = add(tr("&Toolbar"), "showToolBar", layout.toolBar);
    m_showNavigationBarAction = add(tr("&Address bar"), "showNavigationBar", layout.navigationBar);
    m_showSidePanelAction = add(tr("&Side panel"), "showSidePanel", layout.sidePanel);
    m_showSidePanelAction->setShortcut(QKeySequence(Qt::Key_F9));
    m_showStatusBarAction = add(tr("Status &bar"), "showStatusBar", layout.statusBar);
}

void MainWindow::warn(const QString &message)
{
    m_warning = message;
    statusBar()->showMessage(message);
    applyLayout();
}

void MainWindow::applyLayout()
{
    if (m_toolBar)
        m_toolBar->setVisible(m_showToolBarAction->isChecked());
    if (m_navigationBar)
        m_navigationBar->setVisible(m_showNavigationBarAction->isChecked());
    if (m_sidePanel)
        m_sidePanel->setVisible(m_showSidePanelAction->isChecked());
    // Hidden, the status bar still shows an error, or that filters are on,
    // while there is one.
    statusBar()->setVisible(m_showStatusBarAction->isChecked() || !m_warning.isEmpty()
                            || m_settings.filters().active());
}

void MainWindow::createThemeMenu(QMenu *menu)
{
    auto *group = new QActionGroup(menu);
    const core::Theme current = m_settings.theme();
    const auto add = [this, menu, group, current](const QString &text, const char *name, core::Theme theme) {
        QAction *action = menu->addAction(text);
        action->setObjectName(QLatin1String(name));
        action->setCheckable(true);
        action->setChecked(theme == current);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, theme]() {
            m_settings.setTheme(theme);
            m_settings.sync();
            applyTheme(theme);
        });
    };
    add(tr("As the &desktop"), "themeSystem", core::Theme::System);
    add(tr("&Light"), "themeLight", core::Theme::Light);
    add(tr("&Dark"), "themeDark", core::Theme::Dark);
}

bool MainWindow::keepChangedOpenedFiles()
{
    if (!m_openedFiles)
        return true;
    const QStringList changed = changedOpenedFiles(m_openedFiles->path());
    if (changed.isEmpty())
        return true;
    // PeaZip asks whether to update the archive; CeaZip saves copies.
    QMessageBox ask(QMessageBox::Question, tr("Changed files"),
                    tr("These files opened from archives were changed since, or saved beside them:"),
                    QMessageBox::NoButton, this);
    QStringList names;
    for (const QString &path : changed)
        names << QFileInfo(path).fileName();
    ask.setInformativeText(names.join(QLatin1Char('\n')) + QStringLiteral("\n\n")
                           + tr("They are in a temporary folder removed when CeaZip closes. Save copies of them "
                                "elsewhere?"));
    ask.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    ask.button(QMessageBox::Save)->setText(tr("Save copies..."));
    ask.setDefaultButton(QMessageBox::Save);
    const int answer = ask.exec();
    if (answer != QMessageBox::Save && answer != QMessageBox::Discard)
        return false;
    if (answer == QMessageBox::Save) {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Save copies to"), QDir::homePath());
        if (folder.isEmpty())
            return false;
        QStringList failed;
        for (const QString &path : changed) {
            auto taken = [](const QString &p) { return QFileInfo::exists(p) || QFileInfo(p).isSymLink(); };
            QString target = QDir(folder).filePath(QFileInfo(path).fileName());
            if (taken(target))
                target = core::freeNumberedPath(target, taken);
            if (!QFile::copy(path, target))
                failed << QFileInfo(path).fileName();
        }
        if (!failed.isEmpty()) {
            QMessageBox::warning(this, tr("Changed files"),
                                 tr("These could not be copied to %1, so CeaZip stays open:\n\n%2")
                                     .arg(folder, failed.join(QLatin1Char('\n'))));
            return false;
        }
    }
    // Answered: not asked about again, unless changed again (closing once
    // a restart was asked for).
    recordOpenedFiles(m_openedFiles->path(), changed);
    return true;
}

void MainWindow::removeLeftOpenedFolders()
{
    const QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    const QFileInfoList folders =
        cache.entryInfoList({QStringLiteral("opened-*")}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
    // Those from an older CeaZip, offered below unless in use: looked for
    // all at once.
    QStringList older;
    for (const QFileInfo &folder : folders) {
        if (!folder.isSymLink() && !QFileInfo::exists(folder.filePath() + QLatin1Char('/') + kKeptMarker)
            && fromOlderVersion(folder.filePath()))
            older << folder.filePath();
    }
    const QSet<QString> olderInUse = olderFoldersInUse(older);
    QStringList kept;
    QStringList files;
    for (const QFileInfo &folder : folders) {
        if (folder.isSymLink())
            continue;
        // Kept when the user was asked last: left, without a word.
        if (QFileInfo::exists(folder.filePath() + QLatin1Char('/') + kKeptMarker))
            continue;
        QLockFile lock(folder.filePath() + QStringLiteral("/.lock"));
        // Held by a running CeaZip: in use. Without a lock (just made, or
        // from before locks), left for a minute. Its age read first:
        // locking changes it.
        const bool recent = folder.lastModified().secsTo(QDateTime::currentDateTime()) < 60;
        const bool hadLock = QFileInfo::exists(lock.fileName());
        if (!hadLock && recent)
            continue;
        // From a CeaZip before locks and manifests: what in it was changed
        // is not known, so all of it is offered, unless in use: then left
        // alone this time, without a word. Not locked, which would take it
        // for this version's next time.
        if (!hadLock && !QFileInfo::exists(folder.filePath() + QLatin1Char('/') + kManifest)) {
            if (olderInUse.contains(folder.filePath()))
                continue;
            QStringList inside;
            QDirIterator it(folder.filePath(), QDir::Files | QDir::Hidden | QDir::System,
                            QDirIterator::Subdirectories);
            while (it.hasNext())
                inside << it.next();
            if (inside.isEmpty()) {
                QDir(folder.filePath()).removeRecursively();
            } else {
                kept << folder.filePath();
                files << inside;
            }
            continue;
        }
        if (!lock.tryLock(0))
            continue;
        // Files changed since they were opened, or saved there: kept, and
        // the user asked.
        const QStringList changed = changedOpenedFiles(folder.filePath());
        if (!changed.isEmpty()) {
            kept << folder.filePath();
            files << changed;
            continue;
        }
        QDir(folder.filePath()).removeRecursively();
    }
    if (kept.isEmpty())
        return;
    QTimer::singleShot(0, this, [this, kept, files]() { askAboutKeptFolders(kept, files); });
}

void MainWindow::askAboutKeptFolders(const QStringList &kept, const QStringList &files)
{
    auto *box = new QMessageBox(QMessageBox::Information, tr("Changed files kept"),
                                tr("CeaZip did not close properly last time, and files opened from archives "
                                   "were changed then, or saved beside them (or were left by an older "
                                   "version of CeaZip). They were kept in:"),
                                QMessageBox::NoButton, this);
    box->setInformativeText(kept.join(QLatin1Char('\n')) + QStringLiteral("\n\n")
                            + tr("Open the folder to copy what you need from it. Delete removes it now. Keep "
                                 "leaves it where it is, and CeaZip does not ask about it again: delete it "
                                 "yourself once done."));
    box->setDetailedText(files.join(QLatin1Char('\n')));
    QPushButton *openButton = box->addButton(kept.size() == 1 ? tr("Open folder") : tr("Open folders"),
                                             QMessageBox::AcceptRole);
    openButton->setObjectName(QStringLiteral("openKept"));
    QPushButton *deleteButton = box->addButton(tr("Delete"), QMessageBox::DestructiveRole);
    deleteButton->setObjectName(QStringLiteral("deleteKept"));
    // None for Escape: keeping for good is chosen, not a way out.
    QPushButton *keepButton = box->addButton(tr("Keep"), QMessageBox::ActionRole);
    keepButton->setObjectName(QStringLiteral("keepKept"));
    box->setDefaultButton(openButton);
    box->setAttribute(Qt::WA_DeleteOnClose);
    connect(box, &QMessageBox::buttonClicked, this,
            [this, kept, openButton, deleteButton, keepButton](QAbstractButton *clicked) {
                if (clicked == openButton) {
                    // Asked about again next time.
                    go(core::diskLocation(kept.size() == 1 ? kept.first() : QFileInfo(kept.first()).absolutePath()),
                       Move::Visit);
                    return;
                }
                QStringList failed;
                QStringList inUse;
                // From an older CeaZip, and in use since they were
                // offered: looked for all at once.
                QStringList older;
                if (clicked == deleteButton)
                    std::copy_if(kept.cbegin(), kept.cend(), std::back_inserter(older), fromOlderVersion);
                const QSet<QString> olderInUse = olderFoldersInUse(older);
                for (const QString &folder : kept) {
                    if (clicked == keepButton) {
                        QFile marker(folder + QLatin1Char('/') + kKeptMarker);
                        if (!marker.open(QIODevice::WriteOnly))
                            failed << folder;
                        continue;
                    }
                    if (clicked != deleteButton)
                        continue;
                    if (olderInUse.contains(folder)) {
                        inUse << folder;
                        continue;
                    }
                    // Taken by a CeaZip started meanwhile: left to it.
                    QLockFile lock(folder + QStringLiteral("/.lock"));
                    if (lock.tryLock(0) && !QDir(folder).removeRecursively())
                        failed << folder;
                }
                if (!failed.isEmpty()) {
                    QMessageBox::warning(this, tr("Changed files kept"),
                                         (clicked == keepButton ? tr("These could not be marked as kept, so "
                                                                     "CeaZip asks about them again:")
                                                                : tr("These could not be deleted:"))
                                             + QStringLiteral("\n\n") + failed.join(QLatin1Char('\n')));
                }
                if (!inUse.isEmpty()) {
                    QMessageBox::warning(this, tr("Changed files kept"),
                                         tr("These are in use, by a CeaZip running or by another program, so "
                                            "they were not deleted:")
                                             + QStringLiteral("\n\n") + inUse.join(QLatin1Char('\n')));
                }
            });
    box->open();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Names that are not UTF-8 being matched for an extraction: stopped,
    // nothing extracted, and the window closed once it has (from the event
    // loop, where closing the last window quits CeaZip; not from the loop
    // waiting for it).
    if (m_stopMatching) {
        m_stopMatching();
        event->ignore();
        return;
    }
    if (!keepChangedOpenedFiles()) {
        event->ignore();
        return;
    }
    m_settings.setWindowGeometry(saveGeometry());
    m_settings.sync();
    QMainWindow::closeEvent(event);
}

void MainWindow::openSettings()
{
    SettingsChoice current;
    current.languageFile = m_settings.languageFile();
    current.theme = m_settings.theme();
    current.layout = m_settings.layout();
    // The saved view: the window's can differ (a bookmark opened in the
    // other view).
    current.archiveView = m_settings.archiveView();
    current.browsePackages = m_browsePackagesAction->isChecked();
    current.saveHistory = m_saveHistoryAction->isChecked();
    current.overwrite = m_settings.overwritePolicy();
    // The languages the Language menu offers, in its order.
    QList<LanguageChoice> languages;
    const auto *languageMenu = findChild<QMenu *>(QStringLiteral("languageMenu"));
    const QList<QAction *> languageActions = languageMenu ? languageMenu->actions() : QList<QAction *>();
    for (const QAction *action : languageActions) {
        if (!action->isSeparator())
            languages.append({action->text(), action->data().toString()});
    }
    SettingsDialog dialog(current, languages, core::findSevenZip(QCoreApplication::applicationDirPath()), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const SettingsChoice chosen = dialog.choice();
    // Through the menus' own actions, which save and apply each.
    if (chosen.theme != current.theme) {
        const char *name = chosen.theme == core::Theme::Dark    ? "themeDark"
                           : chosen.theme == core::Theme::Light ? "themeLight"
                                                                : "themeSystem";
        if (auto *theme = findChild<QAction *>(QLatin1String(name)))
            theme->trigger();
    }
    m_showToolBarAction->setChecked(chosen.layout.toolBar);
    m_showNavigationBarAction->setChecked(chosen.layout.navigationBar);
    m_showSidePanelAction->setChecked(chosen.layout.sidePanel);
    m_showStatusBarAction->setChecked(chosen.layout.statusBar);
    if (chosen.archiveView != current.archiveView) {
        m_flatAction->setChecked(chosen.archiveView == core::ArchiveView::Flat);
        m_settings.setArchiveView(chosen.archiveView);
        m_settings.sync();
    }
    m_browsePackagesAction->setChecked(chosen.browsePackages);
    m_saveHistoryAction->setChecked(chosen.saveHistory);
    if (chosen.overwrite != current.overwrite) {
        m_settings.setOverwritePolicy(chosen.overwrite);
        m_settings.sync();
    }
    // Last: it may start CeaZip again.
    if (chosen.languageFile != current.languageFile) {
        for (QAction *action : languageActions) {
            if (action->data().toString() == chosen.languageFile) {
                action->trigger();
                break;
            }
        }
    }
}

void MainWindow::createLanguageMenu(QMenu *menu)
{
    menu->setObjectName(QStringLiteral("languageMenu"));
    auto *group = new QActionGroup(menu);
    const QString current = m_settings.languageFile();

    auto addLanguage = [&](const QString &label, const QString &fileName) {
        QAction *action = menu->addAction(label);
        action->setData(fileName);
        action->setCheckable(true);
        action->setChecked(fileName == current);
        action->setActionGroup(group);
        connect(action, &QAction::triggered, this, [this, fileName, label]() {
            if (fileName == m_settings.languageFile())
                return;
            // Saved first, so a new CeaZip reads it.
            m_settings.setLanguageFile(fileName);
            m_settings.sync();
            // Read at start, as in PeaZip ("requires restarting PeaZip").
            // Its words and Yes/No, which its language files translate, so
            // a reader of the language shown can answer.
            QMessageBox ask(QMessageBox::Question, QStringLiteral("CeaZip"),
                            QStringLiteral("%1: %2").arg(
                                label, tr("requires restarting the application to apply")),
                            QMessageBox::Yes | QMessageBox::No, this);
            QString detail = tr("Restart CeaZip now?");
            if (m_openedFiles) {
                // Their folder goes with this window.
                detail.prepend(tr("Files opened from archives are removed when CeaZip "
                                  "closes: save any changes to them elsewhere first.")
                               + QLatin1Char('\n'));
            }
            ask.setInformativeText(detail);
            ask.setDefaultButton(QMessageBox::Yes);
            // Changed files asked about first: a Cancel then must not
            // leave the new CeaZip started.
            if (ask.exec() != QMessageBox::Yes || !keepChangedOpenedFiles()) {
                statusBar()->showMessage(tr("The language changes when CeaZip is restarted."));
                return;
            }
            // Back where the window is, unless that is a temporary copy
            // of a file opened from an archive, which goes with this window.
            const QString place = location().isInArchive() ? location().archive : location().folder;
            const bool temporary =
                m_openedFiles && place.startsWith(m_openedFiles->path() + QLatin1Char('/'));
            emit restartRequested(temporary ? QStringList() : QStringList{place});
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
    m_toolBar = toolBar;
    // Shown or hidden from the View menu only.
    toolBar->toggleViewAction()->setVisible(false);
    toolBar->setObjectName(QStringLiteral("archiveToolBar"));
    toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolBar->addAction(m_openAction);
    toolBar->addAction(m_addAction);
    toolBar->addAction(m_extractAction);
    toolBar->addAction(m_testAction);
}

void MainWindow::updateActions()
{
    const bool inArchive = location().isInArchive();
    // Only rows of the folder shown count: a selection can outlive a move.
    bool selection = false;
    if (QItemSelectionModel *model = m_view->selectionModel()) {
        const QModelIndexList rows = model->selectedRows();
        selection = std::any_of(rows.cbegin(), rows.cend(), [this](const QModelIndex &row) {
            return row.parent() == m_view->rootIndex();
        });
    }
    m_addAction->setEnabled(!inArchive && selection);
    m_testAction->setEnabled(inArchive);
    m_extractAction->setEnabled(inArchive);
    m_extractSelectedAction->setEnabled(inArchive && selection);
    m_backAction->setEnabled(m_history.backTarget().has_value());
    m_forwardAction->setEnabled(m_history.forwardTarget().has_value());
    m_upAction->setEnabled(core::parent(location()) != location());
    m_flatAction->setEnabled(inArchive);
    const QString file = selectedDiskFile();
    m_splitAction->setEnabled(!file.isEmpty());
    m_joinAction->setEnabled(core::isFirstRawVolume(file));
    const QStringList items = selectedDiskItems();
    m_checksumsAction->setEnabled(!items.isEmpty());
    m_secureDeleteAction->setEnabled(!items.isEmpty());
    m_renameAction->setEnabled(items.size() == 1);
    m_newFolderAction->setEnabled(!inArchive && m_view->model() == m_diskModel);
    const bool images = std::any_of(items.cbegin(), items.cend(), [](const QString &item) {
        return isEditableImage(item) && QFileInfo(item).isFile();
    });
    for (QAction *imageAction : {m_rotateLeftAction, m_rotateRightAction, m_rotateHalfAction, m_flipAction,
                                 m_mirrorAction, m_resizeImagesAction, m_cropImagesAction})
        imageAction->setEnabled(images);
    m_viewImagesAction->setEnabled(!firstImageToView().isEmpty());
    m_compareAction->setEnabled(items.size() == 2 && QFileInfo(items.at(0)).isFile()
                                && QFileInfo(items.at(1)).isFile());
    const bool comment = inArchive && m_zipComment && m_listed.path == location().archive && !isReading();
    m_commentAction->setEnabled(comment);
    m_commentMarker->setVisible(comment && !m_zipComment->bytes.isEmpty());
    m_commentMarker->setToolTip(comment ? plainTip(m_zipComment->text()) : QString());
}

void MainWindow::readComment(const core::ArchiveListing &listing)
{
    m_zipComment.reset();
    const QString archive = m_listed.path;
    // As PeaZip: .zip and .zipx files only (not .apk, .docx, .exe... whose
    // signatures or programs may cover the end of the file), on the disk:
    // not one opened from inside another (a temporary copy).
    const QString suffix = QFileInfo(archive).suffix().toLower();
    const bool copy = m_openedFiles && archive.startsWith(m_openedFiles->path() + QLatin1Char('/'));
    if (listing.type.compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0 && !copy
        && (suffix == QStringLiteral("zip") || suffix == QStringLiteral("zipx")))
        m_zipComment = core::readZipComment(archive);
    updateActions();
}

void MainWindow::editComment()
{
    if (!m_zipComment || m_listed.path != archivePath() || isReading())
        return;
    const QString archive = m_listed.path;
    const QString name = QFileInfo(archive).fileName();
    const core::ZipComment shown = *m_zipComment;
    const bool utf8 = QUtf8StringView(shown.bytes).isValidUtf8();
    CommentDialog dialog(name, shown.text(), this);
    if (!utf8)
        dialog.setReadOnly(tr("This comment is not UTF-8 text (it may come from an older program): it is "
                              "shown, but not changed, so its characters are not lost."));
    else if (!QFileInfo(archive).isWritable())
        dialog.setReadOnly(tr("%1 cannot be written to.").arg(name));
    if (dialog.exec() != QDialog::Accepted || !dialog.changed() || !utf8)
        return;
    // Another archive may have been opened meanwhile, or this one changed.
    if (m_listed.path != archive || !m_zipComment || *m_zipComment != shown || !listingIsCurrent(archive)) {
        QMessageBox::warning(this, tr("Comment"),
                             tr("%1 changed since it was opened: open it again to edit its comment.").arg(name));
        return;
    }
    QString text = dialog.comment();
    // Line ends as the comment had them.
    if (shown.bytes.contains("\r\n"))
        text.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    switch (core::writeZipComment(archive, shown, core::zipCommentBytes(text))) {
    case core::CommentWrite::Written:
        break;
    case core::CommentWrite::Unchanged:
        return;
    case core::CommentWrite::Changed:
        QMessageBox::warning(this, tr("Comment"),
                             tr("%1 changed since it was opened: open it again to edit its comment.").arg(name));
        return;
    case core::CommentWrite::Refused:
        QMessageBox::warning(this, tr("Comment"),
                             tr("The comment holds the bytes that mark the end of a zip archive (\"PK\", 5, 6), "
                                "which would make the archive unreadable: it was not written."));
        return;
    case core::CommentWrite::Failed:
        QMessageBox::warning(this, tr("Comment"),
                             tr("The comment could not be written into %1; the archive is as it was.").arg(name));
        return;
    case core::CommentWrite::Damaged:
        QMessageBox::critical(this, tr("Comment"),
                              tr("Writing the comment into %1 failed part way, and the old comment could not be "
                                 "put back: the archive's comment is damaged (its contents are not).")
                                  .arg(name));
        m_zipComment = core::readZipComment(archive);
        updateActions();
        return;
    }
    // Only the comment changed: the listing stands for the file as it is now.
    const QFileInfo info(archive);
    m_listed.modified = info.lastModified();
    m_listed.size = info.size();
    m_listed.changed = info.metadataChangeTime();
    m_zipComment = core::readZipComment(archive);
    updateActions();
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
    QMessageBox about(QMessageBox::NoIcon, tr("About CeaZip"), text, QMessageBox::Ok, this);
    about.setIconPixmap(windowIcon().pixmap(64, 64));
    allowRichText(&about);
    about.exec();
}

} // namespace ceazip::app
