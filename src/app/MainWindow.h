// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: main window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QMainWindow>
#include <QStringList>

class QAction;
class QMenu;
class QSortFilterProxyModel;
class QTreeView;

namespace ceazip::core {
class Settings;
}

namespace ceazip::launcher {
class TaskRunner;
struct TaskResult;
} // namespace ceazip::launcher

namespace ceazip::app {

// Name filters for the Open dialog: archives CeaZip opens with 7-Zip
// first, then all files.
QStringList openArchiveFilters();

class ArchiveModel;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // settings must outlive the window.
    explicit MainWindow(core::Settings &settings, QWidget *parent = nullptr);

    // Lists the archive at path with 7-Zip and shows its contents. The
    // listing runs in the background; when the archive's headers are
    // encrypted, the user is asked for the password.
    void openArchive(const QString &path);

    // Tests the open archive in a task window.
    void testArchive();

    // Extracts the open archive into a new folder inside parentFolder,
    // named after the archive (see core::extractionFolderName()). With
    // selectedOnly, only the selected items are extracted, keeping their
    // paths. Runs in a task window.
    void extractArchive(const QString &parentFolder, bool selectedOnly);

    // The archive shown, or an empty string.
    QString archivePath() const;

private:
    void createActions();
    void createMenus();
    // Lists the built-in English and the language files found; choosing
    // one saves it for the next start.
    void createLanguageMenu(QMenu *menu);
    void createToolBar();
    void updateActions();
    void showAbout();

    void chooseArchive();
    void chooseExtractFolder(bool selectedOnly);

    void startListing();
    void onListed(const launcher::TaskResult &result);
    void clearArchive();

    // Asks for a password; false when the user cancels.
    bool askPassword(const QString &prompt, QString *password);
    // Asks for the password before working on encrypted contents, unless
    // one is already known. False when the user cancels.
    bool ensureContentsPassword();
    // Path of the 7z program, or an empty string after telling the user
    // that none was found.
    QString sevenZipProgram();
    void runTask(const QString &title, const QStringList &arguments, const QString &outputFolder);
    QStringList selectedPaths() const;

    core::Settings &m_settings;
    ArchiveModel *m_model = nullptr;
    QSortFilterProxyModel *m_proxy = nullptr;
    QTreeView *m_view = nullptr;
    launcher::TaskRunner *m_lister = nullptr;

    QString m_archivePath; // The archive shown.
    QString m_password;    // Its password, once known.
    QString m_pendingPath; // The archive being listed.
    QString m_pendingPassword;
    QString m_sevenZip;

    QAction *m_openAction = nullptr;
    QAction *m_testAction = nullptr;
    QAction *m_extractAction = nullptr;
    QAction *m_extractSelectedAction = nullptr;
};

} // namespace ceazip::app
