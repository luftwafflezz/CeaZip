// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: main window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include "core/Bookmarks.h"
#include "app/ImageTools.h"
#include "core/Location.h"
#include "core/NavigationHistory.h"
#include "core/Secret.h"
#include "core/Selection.h"
#include "core/ZipComment.h"
#include "core/backends/StreamCommand.h"
#include "pea/PasswordList.h"

#include <QDateTime>
#include <QHash>
#include <QMainWindow>
#include <QStringList>
#include <QLockFile>
#include <QTemporaryDir>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

class QAbstractItemModel;
class QTemporaryFile;
class QAction;
class QLabel;
class QComboBox;
class QFileSystemModel;
class QFileSystemWatcher;
class QLineEdit;
class QMenu;
class QModelIndex;
class QStackedWidget;
class QToolBar;
class QTreeWidget;
class QTreeWidgetItem;
class QTreeView;

namespace ceazip::core {
class Settings;
struct ArchiveListing;
} // namespace ceazip::core

namespace ceazip::launcher {
class TaskRunner;
struct TaskResult;
} // namespace ceazip::launcher

namespace ceazip::app {

// Name filters for the Open dialog: archives CeaZip opens with 7-Zip
// first, then all files.
QStringList openArchiveFilters();

class ArchiveModel;
class FoldersFirstProxy;

// PeaZip's browser: one list showing a folder on disk or a folder inside
// an archive, with back, forward, up and an address bar. It starts in the
// home folder.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // MenuTask: never shown, it runs one task a file manager's menu asked
    // for (see MenuTasks). It records no history, and leaves the folders of
    // a crashed CeaZip to a window the user can see.
    enum class Purpose { Browser, MenuTask };

    // settings must outlive the window.
    explicit MainWindow(core::Settings &settings, QWidget *parent = nullptr, Purpose purpose = Purpose::Browser);
    ~MainWindow() override;

    // Goes into the archive at path (see navigate()).
    void openArchive(const QString &path);

    // Tests the archive shown in a task window.
    void testArchive();

    // Extracts the archive shown into a new folder inside parentFolder,
    // named after the archive (see core::extractionFolderName()). With
    // selectedOnly, only the selected items are extracted, keeping their
    // paths inside the archive. Runs in a task window.
    void extractArchive(const QString &parentFolder, bool selectedOnly);

    // Called once a task is over and its dialogs are closed, with whether
    // all of it was done, without a warning.
    using TaskEnd = std::function<void(bool done)>;

    // extractArchive() of the whole archive, always into a folder made for
    // it: nothing there already is skipped, replaced or merged with. Its
    // dialogs close by themselves once done.
    void extractArchiveBeside(const QString &parentFolder, const TaskEnd &end);

    // The Add to archive dialog for inputs (absolute paths), then the task,
    // whose dialogs close by themselves once done.
    void createArchiveOf(const QStringList &inputs, const TaskEnd &end);

    // The archive shown, or an empty string.
    QString archivePath() const;

    // Goes to location, recording it in the history. Inside an archive the
    // archive is listed first (unless it is the one shown, or its listing
    // is still valid); the location changes only once that succeeds.
    void navigate(const core::Location &location);
    // Goes to target's location, then selects target.selected there.
    void showTarget(const core::Target &target);
    void goBack();
    void goForward();
    void goUp();
    core::Location location() const;
    // True while an archive is being listed.
    bool isReading() const;

    // For tests: when set, called in the thread that matches names that
    // are not UTF-8 before it does, with the flag its Cancel sets (a slow
    // match made to order).
    static inline std::function<void(const std::atomic<bool> &)> lookAlikesHookForTests;

signals:
    // The archive openArchive() was given is shown, or could not be (the
    // user told why, and that message closed).
    void archiveOpened();
    void archiveNotOpened();
    // CeaZip should start again with arguments (the place shown) and this
    // window close: a new language is read at start, as in PeaZip.
    void restartRequested(const QStringList &arguments);

protected:
    void closeEvent(QCloseEvent *event) override;
    // Files dropped from a file manager: PeaZip's FormDropFiles.
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    // Visit adds a place to the history, Back and Forward move in it, Stay
    // shows the same place again (refresh), Start replaces the history.
    enum class Move { Visit, Back, Forward, Stay, Start };

    // An archive listing in progress.
    struct PendingListing
    {
        launcher::TaskRunner *runner = nullptr;
        int generation = 0;
        core::Location target;
        Move move = Move::Visit;
        QString select;
        core::Secret secret;
        std::optional<bool> flat;
        // Set to stop a listing read in another thread (PEA).
        std::shared_ptr<std::atomic<bool>> stop;
    };

    // A task run for another part of CeaZip, held by each of its steps: the
    // last one gone, it is over.
    struct Ticket
    {
        explicit Ticket(TaskEnd whenOver)
            : end(std::move(whenOver))
        {
        }
        ~Ticket() { end(done); }
        Q_DISABLE_COPY_MOVE(Ticket)

        TaskEnd end;
        bool done = false;
    };
    using TicketPtr = std::shared_ptr<Ticket>; // Null for the window's own tasks.

    // The archive whose listing ArchiveModel holds, and how the file was
    // when it was listed.
    struct ListedArchive
    {
        QString path;
        QDateTime modified;
        qint64 size = -1;
        core::Secret secret;
        // Status change time: any write or replacement moves it, whatever
        // the modification time is set back to.
        QDateTime changed;
    };

    void createActions();
    void createMenus();
    // Lists the built-in English and the language files found; choosing
    // one saves it for the next start.
    void createLanguageMenu(QMenu *menu);
    void createToolBar();
    void createViewMenu(QMenu *menu);
    void createThemeMenu(QMenu *menu);
    // Options > Settings: the settings in one place.
    void openSettings();
    void applyLayout();
    // A message in the status bar that shows it while there, hidden or not.
    void warn(const QString &message);
    QWidget *createNavigationBar();
    // The side panel: a selector (bookmarks and history join it later) over
    // a folder tree of the disk.
    QWidget *createSidePanel();
    // Shows the folder of the location (or of the archive) in the tree.
    void syncTree();

    // Bookmarks and history (MainWindowPlaces.cpp).
    QWidget *createBookmarkList();
    QWidget *createHistoryList();
    void createPlaceActions();
    void addBookmark();
    void removeBookmark();
    void openBookmark(int index);
    void saveBookmarks();
    void showBookmarks();
    void fillBookmarksMenu();
    void recordHistory();
    void clearHistory();
    void showHistory();

    void setFlatView(bool flat);
    void updateActions();
    void showAbout();

    void chooseArchive();
    void chooseExtractFolder(bool selectedOnly);
    // core::sevenZipLookAlikes() of items among the archive's entries: in
    // another thread when names that are not UTF-8 are among them (some
    // take seconds), the window going on; past a moment a dialog shows,
    // whose Cancel stops it, as closing the window does: nullopt then, with
    // cancelled set, once it has stopped.
    std::optional<QStringList> lookAlikes(const QStringList &items, QString *unnamed, bool *cancelled);

    // The one way the location changes.
    // flat, when given, sets the view inside an archive for this visit,
    // without saving it as the default.
    void go(const core::Location &target, Move move, const QString &select = QString(),
            std::optional<bool> flat = std::nullopt);
    void commit(const core::Location &target, Move move);
    // Leaves the location as it is after a failed move, with a message.
    // Shows message and stays; a Back or Forward target that is gone
    // (dropTarget) is forgotten, so the next press goes past it.
    void refuse(const QString &message, Move move = Move::Visit, bool dropTarget = false);
    void refresh();
    bool listingIsCurrent(const QString &archive) const;
    void showDiskFolder(const QString &folder, const QString &select);
    void showArchiveFolder(const core::Location &target, const QString &select,
                           std::optional<bool> flat);
    // Selects the row named name in the list; false when it is not there
    // (yet).
    bool selectByName(const QString &name);
    void setListModel(QAbstractItemModel *model);
    void activate(const QModelIndex &index);
    void onAddressEntered();
    void onFolderChanged(const QString &path);

    void startListing();
    void onListed(const launcher::TaskResult &result);
    // A listing read, by 7-Zip or (for zstd and brotli) made from the name.
    void showListing(const core::ArchiveListing &listing, const QString &message);
    void cancelReading();
    void showListingStatus(const core::ArchiveListing &listing);

    // Asks for a password; false when the user cancels.
    bool askPassword(const QString &prompt, core::Secret *secret);
    // Asks for the password before working on encrypted contents, unless
    // one is already known. False when the user cancels.
    bool ensureContentsPassword();
    // Path of the 7z program, or an empty string after telling the user
    // that none was found.
    QString sevenZipProgram();
    // zstd or brotli, warning when it is not installed.
    QString streamProgram(core::StreamTool tool);
    // A program other than 7-Zip, found on PATH, or an empty string after
    // telling the user that it was not found.
    QString externalProgram(const QString &name);
    // Runs 7-Zip with arguments in a task dialog, input going to its
    // standard input (the password); the runner reports the end.
    // program is 7-Zip unless given; sevenZipStyle reads progress and exit
    // codes as 7-Zip's (ceazip-pea writes them alike).
    launcher::TaskRunner *runTask(const QString &title, const QStringList &arguments,
                                  const QString &outputFolder, const QByteArray &input,
                                  const QString &program = QString(), bool sevenZipStyle = false);
    void extract(const QString &parentFolder, bool selectedOnly, const TicketPtr &ticket);
    // The runner's dialog closes by itself once done, for a ticket's task.
    static void closeWhenDone(launcher::TaskRunner *runner, const TicketPtr &ticket);
    void extractStream(core::StreamTool tool, const QString &archive, const QString &folder,
                       const TicketPtr &ticket);
    void extractZpaq(const QString &archive, const QString &folder, const QStringList &selected,
                     const TicketPtr &ticket);
    void extractAce(const QString &archive, const QString &folder, bool selectedOnly, const TicketPtr &ticket);
    // ceazip-pea: beside CeaZip, else on PATH; empty after telling the user.
    QString peaProgram();
    void extractPea(const QString &archive, const QString &parentFolder, bool selectedOnly,
                    const TicketPtr &ticket);
    // Extracts one file of the archive shown to a temporary folder, then
    // opens it: browsed if CeaZip can browse it, else with its application.
    void openArchivedFile(const core::ArchiveEntry &entry);
    // Runs program with arguments(staging) writing to a new hidden folder
    // beside folder, then moves what it wrote into folder with the
    // overwrite policy.
    // Its names as of version, checked for any leading out of the folder;
    // then, if none, then. Listed again when the file changed since.
    void checkZpaqNames(const QString &archive, int version, const std::function<void()> &then);
    // A wrong password a task reports is not sent again.
    void forgetWrongPassword(launcher::TaskRunner *runner);
    // Once an extraction into folder succeeded: tar, written by it (from a
    // compressed tarball), extracted in its place when alone there, as
    // PeaZip's tar_atomic; then, if folder was made for it, one folder
    // alone lifted out of it (removeintdir). runner's window is told where
    // the files are. fresh: folder was not there before (madeHere, or for
    // a selection): what is in it is the extraction's.
    void afterExtraction(const QString &folder, bool madeHere, bool fresh, const QString &tar,
                         launcher::TaskRunner *runner, const TicketPtr &ticket);
    // Files under path, extracted there by CeaZip, recorded as opened
    // files are when path is in their folder: not offered on closing.
    void recordOwnExtraction(const QString &path);
    // Paths of a task given in a list file (list) when the command line
    // cannot hold them; false (and said) if they cannot be. Kept for the
    // task: list's owner then is its runner.
    bool spillToListFile(QStringList &arguments, const QStringList &paths, bool sevenZip,
                         std::unique_ptr<QTemporaryFile> &list);
    void extractThroughStaging(const QString &archive, const QString &folder,
                               const QString &program,
                               const std::function<QStringList(const QString &staging)> &arguments,
                               bool sevenZipStyle, const TicketPtr &ticket);
    // Warn and return true when there are names leading out of the folder.
    bool refuseUnsafeNames(const QString &archive, const QStringList &unsafe);
    // Warn and return true when the shown ACE archive is encrypted.
    bool refuseEncryptedAce(const QString &archive);
    void createArchive();
    // The Add to archive dialog for inputs (absolute paths), then the task.
    void createArchiveFrom(const QStringList &inputs, const TicketPtr &ticket = nullptr);
    // The program writing type, warning when it is not installed (then
    // empty).
    QString creatorProgram(core::ArchiveType type);
    // Runs the task creating archive from inputs. tarFolder, when given,
    // holds the one input, a tar made for it, and goes once done.
    void startCreating(const QString &archive, const QStringList &inputs, const core::SevenZipAddOptions &options,
                       const core::Secret &secret, const std::shared_ptr<QTemporaryDir> &tarFolder,
                       const TicketPtr &ticket);
    // The same with a tar of the inputs made first.
    void startTarBefore(const QString &archive, const QStringList &inputs, const core::SevenZipAddOptions &options,
                        const core::Secret &secret, const TicketPtr &ticket);
    // The one file selected in a folder on disk; empty otherwise.
    QString selectedDiskFile() const;
    void splitFile();
    void joinFiles();
    // Files and folders selected in a folder on disk.
    QStringList selectedDiskItems() const;
    void checksumFiles();
    void compareFiles();
    void secureDelete();
    // Tools > Images, on the selected images on the disk.
    QStringList selectedImages() const;
    // Tools > Images > View: PeaZip's image viewer.
    QString firstImageToView() const;
    void viewImages();
    void resizeImages();
    void cropImages();
    void transformImages(const QString &what, ImageJob job);
    // Edit menu: the listed items (in their rows' order), the selection
    // as one flag a row, and selecting.
    QList<core::SelectItem> listedItems() const;
    QList<bool> selectedRows() const;
    void applySelection(const QList<bool> &selected);
    void invertSelection();
    void selectLike();
    void webSearch();
    // Selects name in the list now, or once the list shows it.
    void selectSoon(const QString &name);
    void renameItem();
    void newFolder();
    // The zip comment of the archive just listed, and editing it.
    void readComment(const core::ArchiveListing &listing);
    void editComment();
    void editFilters();
    void openPasswordManager();
    // Selects name once a task writing it in folder succeeds.
    void selectWhenDone(launcher::TaskRunner *runner, const QString &folder, const QString &name);
    // Bookmarks for dropped folders and archives.
    void bookmarkPaths(const QStringList &paths);
    // allSpellings: each name 7-Zip finds an item by (see
    // core::ArchiveTree::spellings).
    QStringList selectedPaths(bool allSpellings = false) const;
    // Edit > Copy paths: PeaZip's copypaths.
    void copyPaths();
    bool browsePackages() const;

    core::Settings &m_settings;
    const Purpose m_purpose;
    QFileSystemModel *m_diskModel = nullptr;
    ArchiveModel *m_model = nullptr;
    FoldersFirstProxy *m_proxy = nullptr;
    QTreeView *m_view = nullptr;
    QLineEdit *m_address = nullptr;
    QFileSystemWatcher *m_watcher = nullptr;
    QFileSystemModel *m_treeModel = nullptr;
    QTreeView *m_tree = nullptr;
    QComboBox *m_sideSelector = nullptr;
    QToolBar *m_toolBar = nullptr;
    QWidget *m_navigationBar = nullptr;
    QWidget *m_sidePanel = nullptr;
    QAction *m_showToolBarAction = nullptr;
    QAction *m_showNavigationBarAction = nullptr;
    QAction *m_showSidePanelAction = nullptr;
    QAction *m_showStatusBarAction = nullptr;
    QString m_warning;
    QStackedWidget *m_sidePages = nullptr;
    QTreeWidget *m_bookmarkList = nullptr;
    QTreeWidget *m_historyList = nullptr;
    QMenu *m_bookmarksMenu = nullptr;
    QList<core::Bookmark> m_bookmarks;

    core::NavigationHistory m_history;
    std::optional<PendingListing> m_pending;
    int m_generation = 0;
    ListedArchive m_listed;
    core::Secret m_secret; // Of the archive shown, once known.
    QList<pea::PasswordEntry> m_savedPasswords; // Once the password manager opened its list.
    // Files opened from archives are extracted here, each to a folder of
    // its own; removed with the window.
    std::unique_ptr<QTemporaryDir> m_openedFiles;
    // Held while this window uses m_openedFiles: folders no running CeaZip
    // holds are left from a crash, and removed on start.
    std::unique_ptr<QLockFile> m_openedLock;
    // Files opened from archives changed since, or saved beside them:
    // offered to be kept before their folder goes. False: stay open.
    bool keepChangedOpenedFiles();
    // Folders of opened files no running CeaZip holds removed; those with
    // changes kept, and the user asked what to do with them (unless told
    // to keep them before).
    void removeLeftOpenedFolders();
    void askAboutKeptFolders(const QStringList &kept, const QStringList &files);
    int m_openedCount = 0;
    // Archives opened from inside others: where each came from, for Up
    // at its root (PeaZip goes back there too).
    QHash<QString, core::Location> m_openedFrom;
    QString m_pendingSelect; // Name to select once the disk folder loads.

    QAction *m_openAction = nullptr;
    QAction *m_addAction = nullptr;
    QAction *m_testAction = nullptr;
    QAction *m_extractAction = nullptr;
    QAction *m_extractSelectedAction = nullptr;
    QAction *m_backAction = nullptr;
    QAction *m_forwardAction = nullptr;
    QAction *m_upAction = nullptr;
    QAction *m_flatAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_browsePackagesAction = nullptr;
    QAction *m_addBookmarkAction = nullptr;
    QAction *m_removeBookmarkAction = nullptr;
    QAction *m_clearHistoryAction = nullptr;
    QAction *m_saveHistoryAction = nullptr;
    QAction *m_splitAction = nullptr;
    QAction *m_joinAction = nullptr;
    QAction *m_checksumsAction = nullptr;
    QAction *m_compareAction = nullptr;
    QAction *m_secureDeleteAction = nullptr;
    QAction *m_rotateLeftAction = nullptr;
    QAction *m_rotateRightAction = nullptr;
    QAction *m_rotateHalfAction = nullptr;
    QAction *m_flipAction = nullptr;
    QAction *m_mirrorAction = nullptr;
    QAction *m_resizeImagesAction = nullptr;
    QAction *m_cropImagesAction = nullptr;
    QAction *m_viewImagesAction = nullptr;
    ImageJob m_lastResize; // The image tools' last choices.
    Crop m_lastCrop;
    bool m_lastCropPercent = false;
    QAction *m_selectAllAction = nullptr;
    QAction *m_invertSelectionAction = nullptr;
    QAction *m_selectAction = nullptr;
    int m_selectByIndex = 0; // The Select... choices last used.
    int m_selectModeIndex = 0;
    QAction *m_webSearchAction = nullptr;
    QAction *m_copyPathsAction = nullptr;
    QAction *m_keyToolsAction = nullptr;
    QList<int> m_webEngines; // Web search choices, as last made.
    bool m_webSeveral = false;
    QAction *m_renameAction = nullptr;
    QAction *m_newFolderAction = nullptr;
    QAction *m_commentAction = nullptr;
    QLabel *m_commentMarker = nullptr;
    std::optional<core::ZipComment> m_zipComment; // Of m_listed, when a zip archive.
    QAction *m_filtersAction = nullptr;
    QLabel *m_filtersMarker = nullptr;
    QAction *m_passwordManagerAction = nullptr;
    // While lookAlikes() waits for its match: stops it, which then ends
    // cancelled and closes the window (closing it meanwhile does so).
    std::function<void()> m_stopMatching;
};

} // namespace ceazip::app
