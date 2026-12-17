// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for browsing folders and archives in the main window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/CommentDialog.h"
#include "app/InputDialog.h"
#include "app/ImageCropDialog.h"
#include "app/ImageResizeDialog.h"
#include "app/KeyToolsDialog.h"
#include "app/ImageViewer.h"
#include "app/MainWindow.h"
#include "app/PasswordDialog.h"
#include "app/PathsDialog.h"
#include "app/SelectDialog.h"
#include "core/Selection.h"
#include "app/WebSearchDialog.h"
#include "app/TaskDialog.h"

#include "core/Bookmarks.h"
#include "core/Location.h"
#include "core/ProcessScan.h"
#include "core/Secret.h"
#include "core/Settings.h"
#include "core/ZipComment.h"
#include "core/backends/SevenZipLocator.h"

#include <QAction>
#include <QGuiApplication>
#include <QClipboard>
#include <QApplication>
#include <QImage>
#include <QSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QLabel>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QMenu>
#include <QAbstractButton>
#include <QMimeData>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QLockFile>
#include <QDateTime>
#include <QScopeGuard>
#include <QTest>
#include <QTimer>

#include <sys/time.h>
#include <QTextDocument>
#include <QTreeView>
#include <QTreeWidget>
#include <QUrl>

#include <unistd.h>

#include "AceWriter.h"
#include "WindowTestSupport.h"

using namespace ceazip;
using core::archiveLocation;
using core::diskLocation;
using core::Location;
using testsupport::writeFile;

Q_DECLARE_METATYPE(ceazip::core::Location)

// Stands in for the desktop: records what QDesktopServices would open.
class UrlRecorder : public QObject
{
    Q_OBJECT

public:
    QList<QUrl> urls;

public slots:
    void open(const QUrl &url) { urls << url; }
};

// What a tooltip shows: its text as Qt renders it.
QString tipText(const QString &tip)
{
    if (!Qt::mightBeRichText(tip))
        return tip;
    QTextDocument document;
    document.setHtml(tip);
    return document.toPlainText().replace(QChar::LineSeparator, QLatin1Char('\n'));
}

class TestBrowser : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        m_sevenZip = core::findSevenZip(QString());
        if (m_sevenZip.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("7-Zip is not installed, and CEAZIP_REQUIRE_7Z is set");
            QSKIP("7-Zip is not installed");
        }
        QVERIFY(m_tmp.isValid());
        m_home = m_tmp.filePath(QStringLiteral("home"));
        qputenv("HOME", QFile::encodeName(m_home));
        // ceazip-pea, built beside ceazip.
        qputenv("PATH", QByteArray(CEAZIP_PEA_DIR) + ':' + qgetenv("PATH"));
        // Language files under the test's home, not the user's.
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_home + QStringLiteral("/.local/share")));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/first/xx.txt"),
                            [this]() {
                                const QString folder = m_home + QStringLiteral("/.local/share/CeaZip/lang");
                                QDir().mkpath(folder);
                                return folder + QStringLiteral("/xx.txt");
                            }()));

        QVERIFY(QDir().mkpath(m_home + QStringLiteral("/folder/inner")));
        writeFile(m_home + QStringLiteral("/notes.txt"), "notes\n");
        writeFile(m_home + QStringLiteral("/x.arc"), "not really FreeArc\n");
        writeFile(m_home + QStringLiteral("/disc.iso"), "not really a disc image\n");
        const QString src = m_tmp.filePath(QStringLiteral("src"));
        writeFile(src + QStringLiteral("/dir/a.txt"), "hello\n");
        writeFile(src + QStringLiteral("/dir/c d.txt"), "spaces\n");
        writeFile(src + QStringLiteral("/b.txt"), "world\n");
        writeFile(src + QStringLiteral("/new.txt"), "new\n");
        sevenZip({QStringLiteral("a"), home("plain.7z"), src + "/dir", src + "/b.txt"});
        sevenZip({QStringLiteral("a"), QStringLiteral("-ppw"), QStringLiteral("-mhe=on"),
                  home("hidden.7z"), src + "/dir", src + "/b.txt"});

        QVERIFY(QDir().mkpath(home("locked")));
        QVERIFY(QFile::setPermissions(home("locked"), QFileDevice::Permissions()));

        QDesktopServices::setUrlHandler(QStringLiteral("file"), &m_desktop, "open");
    }

    void cleanupTestCase()
    {
        QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
        if (!m_home.isEmpty())
            QFile::setPermissions(home("locked"), QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                                      | QFileDevice::ExeOwner);
    }

    void init()
    {
        m_watchers = std::make_unique<QObject>();
        m_desktop.urls.clear();
        m_settingsDir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_settingsDir->isValid());
        m_settings = std::make_unique<core::Settings>(
            m_settingsDir->filePath(QStringLiteral("CeaZip.conf")));
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        QVERIFY(m_view);
        m_address = m_window->findChild<QLineEdit *>(QStringLiteral("addressBar"));
        QVERIFY(m_address);
    }

    void cleanup()
    {
        testsupport::closeOtherWindows(m_window.get());
        m_window.reset();
        m_settings.reset();
        m_settingsDir.reset();
        m_watchers.reset();
    }

    void startsInHome()
    {
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QTRY_VERIFY(names().contains(QStringLiteral("notes.txt")));
        QCOMPARE(m_address->text(), m_home);
    }

    void listsFoldersFirstByName()
    {
        // Folders first, then files, by name, on disk and in archives.
        QTRY_COMPARE(names(), (QStringList{"folder", "locked", "disc.iso", "hidden.7z",
                                           "notes.txt", "plain.7z", "x.arc"}));
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QCOMPARE(names(), (QStringList{"dir", "b.txt"}));
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), diskLocation(m_home));
        QTRY_COMPARE(names().first(), QStringLiteral("folder"));
    }

    void entersFolder()
    {
        activate(QStringLiteral("folder"));
        QTRY_COMPARE(m_window->location(), diskLocation(home("folder")));
        QTRY_COMPARE(names(), QStringList{"inner"});
        QCOMPARE(m_address->text(), home("folder"));
    }

    void entersArchiveByActivation()
    {
        activate(QStringLiteral("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QCOMPARE(sortedNames(), (QStringList{"b.txt", "dir"}));
        QCOMPARE(m_window->archivePath(), home("plain.7z"));
    }

    void entersArchiveFolder()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("dir"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), "dir"));
        QCOMPARE(sortedNames(), (QStringList{"a.txt", "c d.txt"}));
        QCOMPARE(m_address->text(), home("plain.7z") + QStringLiteral("/dir"));
    }

    void upFromArchiveRootSelectsArchive()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), diskLocation(m_home));
        QTRY_COMPARE(selectedNames(), QStringList{"plain.7z"});
    }

    void backAndForwardAcrossArchive()
    {
        m_window->navigate(diskLocation(home("folder")));
        QTRY_COMPARE(m_window->location(), diskLocation(home("folder")));
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));

        m_window->goBack();
        QTRY_COMPARE(m_window->location(), diskLocation(home("folder")));
        QVERIFY(action("forward")->isEnabled());
        m_window->goForward();
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QVERIFY(!action("forward")->isEnabled());
        m_window->goBack();
        m_window->goBack();
        QTRY_COMPARE(m_window->location(), diskLocation(m_home));
        QVERIFY(!action("back")->isEnabled());
    }

    void upDisabledAtRoot()
    {
        QVERIFY(action("up")->isEnabled());
        m_window->navigate(diskLocation(QStringLiteral("/")));
        QTRY_COMPARE(m_window->location(), diskLocation(QStringLiteral("/")));
        QVERIFY(!action("up")->isEnabled());
        QVERIFY(action("back")->isEnabled());
    }

    void typedAddresses_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<bool>("moves");
        QTest::addColumn<QString>("archive"); // relative to home, or empty
        QTest::addColumn<QString>("folder");  // inside the archive, or relative to home
        QTest::addColumn<QString>("selected");

        QTest::newRow("folder") << "~/folder" << true << "" << "folder" << "";
        QTest::newRow("archive folder") << "~/plain.7z/dir/" << true << "plain.7z" << "dir" << "";
        QTest::newRow("plain file") << "~/notes.txt" << true << "" << "" << "notes.txt";
        QTest::newRow("missing") << "~/missing" << false << "" << "" << "";
        QTest::newRow("missing folder in archive")
            << "~/plain.7z/nope" << false << "" << "" << "";
    }

    void typedAddresses()
    {
        QFETCH(QString, typed);
        QFETCH(bool, moves);
        QFETCH(QString, archive);
        QFETCH(QString, folder);
        QFETCH(QString, selected);
        const Location start = m_window->location();
        m_window->statusBar()->clearMessage();

        m_address->setText(typed);
        QTest::keyClick(m_address, Qt::Key_Return);
        QTRY_VERIFY(!m_window->isReading());

        if (!moves) {
            QCOMPARE(m_window->location(), start);
            QCOMPARE(m_address->text(), core::addressText(start));
            QVERIFY(!m_window->statusBar()->currentMessage().isEmpty());
            return;
        }
        const Location expected = archive.isEmpty()
            ? diskLocation(folder.isEmpty() ? m_home : home(folder))
            : archiveLocation(home(archive), folder);
        QTRY_COMPARE(m_window->location(), expected);
        QCOMPARE(m_address->text(), core::addressText(expected));
        if (!selected.isEmpty())
            QTRY_COMPARE(selectedNames(), QStringList{selected});
    }

    void opensOtherFilesWithDesktop()
    {
        activate(QStringLiteral("notes.txt"));
        QCOMPARE(m_desktop.urls, QList<QUrl>{QUrl::fromLocalFile(home("notes.txt"))});
        QCOMPARE(m_window->location(), diskLocation(m_home));
    }

    void unsupportedArchiveSaysSo()
    {
        m_window->statusBar()->clearMessage();
        activate(QStringLiteral("x.arc"));
        QTest::qWait(100);
        QVERIFY(m_desktop.urls.isEmpty());
        QVERIFY(!m_window->isReading());
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QVERIFY(m_window->statusBar()->currentMessage().contains(QStringLiteral("x.arc")));
    }

    void opensFileInsideArchive()
    {
        // Extracted to a folder of its own, then opened as any other file.
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        // With progress and Stop, as any task; gone once the file is out.
        activate(QStringLiteral("b.txt"));
        QVERIFY(m_window->findChild<app::TaskDialog *>());
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        const QString opened = m_desktop.urls.first().toLocalFile();
        // On disk with the cache, not in /tmp (often memory).
        QVERIFY2(opened.startsWith(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)),
                 qPrintable(opened));
        QCOMPARE(QFileInfo(opened).fileName(), QStringLiteral("b.txt"));
        QCOMPARE(testsupport::readFile(opened), QByteArray("world\n"));
        QCOMPARE(m_window->location(), archiveLocation(home("plain.7z")));

        // A file in a folder of the archive; and the same file again, as a
        // copy of its own (the first may still be open).
        activate(QStringLiteral("dir"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), QStringLiteral("dir")));
        activate(QStringLiteral("c d.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 2);
        QCOMPARE(testsupport::readFile(m_desktop.urls.at(1).toLocalFile()), QByteArray("spaces\n"));
        activate(QStringLiteral("c d.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 3);
        QVERIFY(m_desktop.urls.at(2) != m_desktop.urls.at(1));
        QCOMPARE(testsupport::readFile(m_desktop.urls.at(2).toLocalFile()), QByteArray("spaces\n"));

        // Removed with the window.
        const QString folder = QFileInfo(opened).absolutePath();
        QVERIFY(QFileInfo::exists(folder));
        m_window.reset();
        QVERIFY(!QFileInfo::exists(opened));
    }

    void opensFileWithTheKnownPassword()
    {
        int asked = 0;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        m_window->openArchive(home("hidden.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("hidden.7z")));
        activate(QStringLiteral("b.txt *"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QCOMPARE(testsupport::readFile(m_desktop.urls.first().toLocalFile()), QByteArray("world\n"));
        QCOMPARE(asked, 1);
    }

    // A keyfile's hash goes before the password, as in PeaZip.
    void opensSevenZipWithAKeyfile()
    {
        const QString key = m_tmp.filePath(QStringLiteral("key.bin"));
        writeFile(key, "a key\n");
        const QString src = m_tmp.filePath(QStringLiteral("src"));
        const QString archive = m_tmp.filePath(QStringLiteral("keyed.7z"));
        sevenZip({QStringLiteral("a"), QStringLiteral("-p") + *core::keyfileHash(key) + QStringLiteral("pw"),
                  QStringLiteral("-mhe=on"), archive, src + "/b.txt"});
        whenShown<app::PasswordDialog>([&key](app::PasswordDialog *dialog) {
            dialog->setSecret(core::Secret{QStringLiteral("pw"), key, {}});
            dialog->accept();
        });
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->location(), archiveLocation(archive));
        activate(QStringLiteral("b.txt *"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QCOMPARE(testsupport::readFile(m_desktop.urls.first().toLocalFile()), QByteArray("world\n"));
    }

    // PEA takes the keyfile itself.
    void opensPeaWithAKeyfile()
    {
        const QString key = m_tmp.filePath(QStringLiteral("key.bin"));
        writeFile(key, "a key\n");
        const QString src = m_tmp.filePath(QStringLiteral("src"));
        const QString base = m_tmp.filePath(QStringLiteral("keyed"));
        QProcess pea;
        pea.start(QStringLiteral(CEAZIP_PEA_DIR "/ceazip-pea"),
                  {QStringLiteral("PEA"), base, QStringLiteral("0"), QStringLiteral("PCOMPRESS2"),
                   QStringLiteral("SHA3_256"), QStringLiteral("CRC32"), QStringLiteral("EAX256"),
                   QStringLiteral("BATCH"), QStringLiteral("pw"), key, QStringLiteral("FROMCL"),
                   src + "/b.txt"});
        QVERIFY(pea.waitForFinished(60000));
        QVERIFY2(pea.exitCode() == 0, pea.readAllStandardOutput().constData());
        int asked = 0;
        whenShown<app::PasswordDialog>([this, &key, &asked](app::PasswordDialog *dialog) {
            // Without the keyfile first: asked again.
            ++asked;
            whenShown<app::PasswordDialog>([&key, &asked](app::PasswordDialog *again) {
                ++asked;
                again->setSecret(core::Secret{QStringLiteral("pw"), key, {}});
                again->accept();
            });
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        const QString archive = base + QStringLiteral(".pea");
        m_window->openArchive(archive);
        QTRY_COMPARE_WITH_TIMEOUT(m_window->location(), archiveLocation(archive), 20000);
        QCOMPARE(asked, 2);
        QTRY_COMPARE(names(), QStringList{"b.txt"});
        // ceazip-pea is given the keyfile too.
        QTRY_VERIFY(!m_window->isReading());
        action("test")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(taskFinished()
                                     && taskDialogText().contains(QStringLiteral("Everything is OK")),
                                 20000);
        visibleTaskDialog()->reject();
        QTRY_VERIFY(!visibleTaskDialog());
    }

    // Made by PeaZip with a keyfile and no password: "default" is the
    // password it used.
    void opensPeaWithAKeyfileOnly()
    {
        const QString key = m_tmp.filePath(QStringLiteral("key.bin"));
        writeFile(key, "a key\n");
        const QString src = m_tmp.filePath(QStringLiteral("src"));
        const QString base = m_tmp.filePath(QStringLiteral("keyonly"));
        QProcess pea;
        pea.start(QStringLiteral(CEAZIP_PEA_DIR "/ceazip-pea"),
                  {QStringLiteral("PEA"), base, QStringLiteral("0"), QStringLiteral("PCOMPRESS2"),
                   QStringLiteral("SHA3_256"), QStringLiteral("CRC32"), QStringLiteral("EAX256"),
                   QStringLiteral("BATCH"), QStringLiteral("default"), key, QStringLiteral("FROMCL"),
                   src + "/b.txt"});
        QVERIFY(pea.waitForFinished(60000));
        QVERIFY2(pea.exitCode() == 0, pea.readAllStandardOutput().constData());
        whenShown<app::PasswordDialog>([&key](app::PasswordDialog *dialog) {
            dialog->setSecret(core::Secret{QString(), key, {}});
            dialog->accept();
        });
        const QString archive = base + QStringLiteral(".pea");
        m_window->openArchive(archive);
        QTRY_COMPARE_WITH_TIMEOUT(m_window->location(), archiveLocation(archive), 20000);
        QTRY_VERIFY(!m_window->isReading());
        action("test")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(taskFinished()
                                     && taskDialogText().contains(QStringLiteral("Everything is OK")),
                                 20000);
        visibleTaskDialog()->reject();
        QTRY_VERIFY(!visibleTaskDialog());
    }

    // A zip archive's comment: marked in the status bar, and edited with
    // Archive > Comment (written into the archive in place).
    void zipCommentIsShownAndEdited()
    {
        const QString src = m_tmp.filePath(QStringLiteral("src"));
        const QString zip = m_tmp.filePath(QStringLiteral("commented.zip"));
        sevenZip({QStringLiteral("a"), QStringLiteral("-tzip"), zip, src + "/b.txt"});
        QCOMPARE(core::writeZipComment(zip, *core::readZipComment(zip), "hello"), core::CommentWrite::Written);
        m_window->openArchive(zip);
        QTRY_COMPARE(m_window->location(), archiveLocation(zip));
        auto *marker = m_window->findChild<QLabel *>(QStringLiteral("commentMarker"));
        QVERIFY(marker);
        QTRY_VERIFY(marker->isVisible());
        QCOMPARE(tipText(marker->toolTip()), QStringLiteral("hello"));
        QVERIFY(action("comment")->isEnabled());

        whenShown<app::CommentDialog>([](app::CommentDialog *dialog) {
            QCOMPARE(dialog->comment(), QStringLiteral("hello"));
            // Review finding: shown as HTML, a comment could load any
            // local file (<img src="/dev/zero"> never ends).
            dialog->findChild<QPlainTextEdit *>(QStringLiteral("comment"))
                ->setPlainText(QStringLiteral("<img src=\"/dev/zero\"> changed"));
            dialog->accept();
        });
        action("comment")->trigger();
        QTRY_COMPARE(core::readZipComment(zip)->bytes, QByteArray("<img src=\"/dev/zero\"> changed"));
        QTRY_COMPARE(tipText(marker->toolTip()), QStringLiteral("<img src=\"/dev/zero\"> changed"));
        // Still a sound archive.
        QTRY_COMPARE(names(), QStringList{"b.txt"});

        // Emptied: no marker.
        whenShown<app::CommentDialog>([](app::CommentDialog *dialog) {
            dialog->findChild<QPlainTextEdit *>(QStringLiteral("comment"))->clear();
            dialog->accept();
        });
        action("comment")->trigger();
        QTRY_VERIFY(core::readZipComment(zip)->bytes.isEmpty());
        QTRY_VERIFY(!marker->isVisible());

        // Other types have none CeaZip can write.
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QVERIFY(!action("comment")->isEnabled());
    }

    // Comments that are not UTF-8 (CP437, from old tools) are shown, not
    // rewritten; CR LF line ends are kept; only .zip and .zipx files (not
    // .apk, .docx...); an archive changed outside is not written to.
    void zipCommentsAreKeptSafe()
    {
        const QString src = m_tmp.filePath(QStringLiteral("src"));
        const QString zip = m_tmp.filePath(QStringLiteral("old.zip"));
        sevenZip({QStringLiteral("a"), QStringLiteral("-tzip"), zip, src + "/b.txt"});
        QCOMPARE(core::writeZipComment(zip, *core::readZipComment(zip), "Caf\x82 \x9c"), core::CommentWrite::Written);
        m_window->openArchive(zip);
        QTRY_COMPARE(m_window->location(), archiveLocation(zip));
        bool readOnly = false;
        whenShown<app::CommentDialog>([&readOnly](app::CommentDialog *dialog) {
            readOnly = dialog->findChild<QPlainTextEdit *>(QStringLiteral("comment"))->isReadOnly();
            dialog->accept();
        });
        action("comment")->trigger();
        QTRY_VERIFY(readOnly);
        QCOMPARE(core::readZipComment(zip)->bytes, QByteArray("Caf\x82 \x9c"));

        QCOMPARE(core::writeZipComment(zip, *core::readZipComment(zip), "a\r\nb"), core::CommentWrite::Written);
        action("refresh")->trigger();
        QTRY_VERIFY(!m_window->isReading());
        whenShown<app::CommentDialog>([](app::CommentDialog *dialog) {
            dialog->findChild<QPlainTextEdit *>(QStringLiteral("comment"))->appendPlainText(QStringLiteral("c"));
            dialog->accept();
        });
        action("comment")->trigger();
        QTRY_COMPARE(core::readZipComment(zip)->bytes, QByteArray("a\r\nb\r\nc"));

        // Changed by another program while shown: not written.
        sevenZip({QStringLiteral("a"), QStringLiteral("-tzip"), zip, src + "/new.txt"});
        QString warned;
        whenShown<app::CommentDialog>([this, &warned](app::CommentDialog *dialog) {
            whenShown<QMessageBox>([&warned](QMessageBox *box) {
                warned = box->text();
                box->accept();
            });
            dialog->findChild<QPlainTextEdit *>(QStringLiteral("comment"))->setPlainText(QStringLiteral("mine"));
            dialog->accept();
        });
        action("comment")->trigger();
        QTRY_VERIFY(!warned.isEmpty());
        QVERIFY(core::readZipComment(zip)->bytes != QByteArray("mine"));

        const QString apk = m_tmp.filePath(QStringLiteral("app.apk"));
        QVERIFY(QFile::copy(zip, apk));
        m_window->openArchive(apk);
        QTRY_COMPARE(m_window->location(), archiveLocation(apk));
        QTRY_VERIFY(!m_window->isReading());
        QVERIFY(!action("comment")->isEnabled());
    }

    // Edit > Select... (PeaZip's unitselect): like the current item, adding
    // to or taking from the selection; select all and invert.
    void selectLikeTheCurrentItem()
    {
        const QString folder = m_tmp.filePath(QStringLiteral("select"));
        writeFile(folder + QStringLiteral("/a.txt"), "1");
        writeFile(folder + QStringLiteral("/b.txt"), "22");
        writeFile(folder + QStringLiteral("/c.log"), "333");
        QVERIFY(QDir().mkpath(folder + QStringLiteral("/sub")));
        m_window->navigate(diskLocation(folder));
        QTRY_VERIFY(rowNamed(QStringLiteral("sub")).isValid() && rowNamed(QStringLiteral("c.log")).isValid());
        m_view->setCurrentIndex(rowNamed(QStringLiteral("a.txt")));
        const auto choose = [this](int by, int mode, const char *button = nullptr) {
            whenShown<app::SelectDialog>([by, mode, button](app::SelectDialog *dialog) {
                dialog->findChild<QComboBox *>(QStringLiteral("selectBy"))->setCurrentIndex(by);
                dialog->findChild<QComboBox *>(QStringLiteral("selectMode"))->setCurrentIndex(mode);
                if (button)
                    dialog->findChild<QAbstractButton *>(QLatin1String(button))->click();
                else
                    dialog->accept();
            });
            action("select")->trigger();
        };
        const auto selected = [this]() {
            QStringList names = selectedNames();
            names.sort();
            return names;
        };
        choose(0, 0); // Same type as a.txt.
        QTRY_COMPARE(selected(), (QStringList{"a.txt", "b.txt"}));
        choose(24, 1); // Add: within 10% of a.txt's size (1 byte): none more.
        QTRY_COMPARE(selected(), (QStringList{"a.txt", "b.txt"}));
        // The current item moves without the selection (as Ctrl+arrows).
        m_view->selectionModel()->setCurrentIndex(rowNamed(QStringLiteral("c.log")), QItemSelectionModel::NoUpdate);
        choose(0, 1); // Add: the same type as c.log.
        QTRY_COMPARE(selected(), (QStringList{"a.txt", "b.txt", "c.log"}));
        choose(0, 2); // Take out: the same type as c.log.
        QTRY_COMPARE(selected(), (QStringList{"a.txt", "b.txt"}));
        m_view->selectionModel()->setCurrentIndex(rowNamed(QStringLiteral("a.txt")), QItemSelectionModel::NoUpdate);
        choose(29, 2); // Take out: larger or the same size as a.txt.
        QTRY_COMPARE(selected(), QStringList{});
        choose(3, 0); // Attributes (permissions) like a.txt's: the files.
        QTRY_COMPARE(selected(), (QStringList{"a.txt", "b.txt", "c.log"}));
        choose(1, 0); // First letter, either case.
        QTRY_COMPARE(selected(), QStringList{"a.txt"});
        choose(0, 0, "invert");
        QTRY_COMPARE(selected(), (QStringList{"b.txt", "c.log", "sub"}));
        choose(0, 0, "all");
        QTRY_COMPARE(selected(), (QStringList{"a.txt", "b.txt", "c.log", "sub"}));
        // Packed sizes only where there are some: in archives.
        int count = 0;
        whenShown<app::SelectDialog>([&count](app::SelectDialog *dialog) {
            count = dialog->findChild<QComboBox *>(QStringLiteral("selectBy"))->count();
            dialog->reject();
        });
        action("select")->trigger();
        QTRY_COMPARE(count, 31);
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QTRY_VERIFY(rowNamed(QStringLiteral("b.txt")).isValid());
        m_view->setCurrentIndex(rowNamed(QStringLiteral("b.txt")));
        count = 0;
        whenShown<app::SelectDialog>([&count](app::SelectDialog *dialog) {
            count = dialog->findChild<QComboBox *>(QStringLiteral("selectBy"))->count();
            dialog->findChild<QComboBox *>(QStringLiteral("selectBy"))->setCurrentIndex(0);
            dialog->findChild<QComboBox *>(QStringLiteral("selectMode"))->setCurrentIndex(0);
            dialog->accept();
        });
        action("select")->trigger();
        QTRY_COMPARE(count, 43);
        QTRY_COMPARE(selected(), QStringList{"b.txt"});
        // Packed size, larger than b.txt's: "dir" is a folder; none.
        // Smaller or equal: b.txt (its own); packed sizes, not sizes.
        int by = -1;
        whenShown<app::SelectDialog>([&by](app::SelectDialog *dialog) {
            auto *combo = dialog->findChild<QComboBox *>(QStringLiteral("selectBy"));
            combo->setCurrentIndex(39); // Packed size | smaller or equal.
            by = int(dialog->by());
            QCOMPARE(dialog->sizeOf(), core::SizeOf::Packed);
            dialog->accept();
        });
        action("select")->trigger();
        QTRY_COMPARE(by, int(core::SelectBy::SmallerOrSame));
        QTRY_COMPARE(selected(), QStringList{"b.txt"});
        // On the disk, without packed sizes, the same choice by size.
        m_window->navigate(diskLocation(folder));
        QTRY_VERIFY(rowNamed(QStringLiteral("a.txt")).isValid());
        int shown = -1;
        whenShown<app::SelectDialog>([&shown](app::SelectDialog *dialog) {
            shown = dialog->findChild<QComboBox *>(QStringLiteral("selectBy"))->currentIndex();
            dialog->reject();
        });
        action("select")->trigger();
        QTRY_COMPARE(shown, 27); // Size | smaller or equal.
    }

    // Ctrl+A selects every listed item wherever the focus is in the
    // window, except in a text field, where it selects the text.
    void selectAllShortcut()
    {
        m_window->navigate(diskLocation(m_home));
        QTRY_VERIFY(rowNamed(QStringLiteral("notes.txt")).isValid());
        auto *tree = m_window->findChild<QTreeView *>(QStringLiteral("folderTree"));
        QVERIFY(tree);
        tree->setFocus();
        QTRY_VERIFY(tree->hasFocus());
        QTest::keySequence(m_window.get(), QKeySequence::SelectAll);
        QTRY_COMPARE(m_view->selectionModel()->selectedRows().size(), m_view->model()->rowCount(m_view->rootIndex()));
        m_view->clearSelection();
        m_address->setFocus();
        QTRY_VERIFY(m_address->hasFocus());
        QTest::keySequence(m_address, QKeySequence::SelectAll);
        QCOMPARE(m_address->selectedText(), m_address->text());
        QVERIFY(m_view->selectionModel()->selectedRows().isEmpty());
    }

    // Tools > Search the web... (unitweb): for the current item's name.
    void webSearchForTheCurrentItem()
    {
        UrlRecorder web;
        QDesktopServices::setUrlHandler(QStringLiteral("https"), &web, "open");
        m_window->navigate(diskLocation(m_home));
        QTRY_VERIFY(rowNamed(QStringLiteral("notes.txt")).isValid());
        m_view->setCurrentIndex(rowNamed(QStringLiteral("notes.txt")));
        QString query;
        whenShown<app::WebSearchDialog>([&query](app::WebSearchDialog *dialog) {
            query = dialog->findChild<QLineEdit *>(QStringLiteral("query"))->text();
            dialog->findChild<QCheckBox *>(QStringLiteral("engine4"))->click();
            dialog->accept();
        });
        action("webSearch")->trigger();
        QTRY_COMPARE(web.urls, QList<QUrl>{QUrl(QStringLiteral("https://duckduckgo.com/?q=notes.txt&ia=web"))});
        QCOMPARE(query, QStringLiteral("notes.txt"));
        // The engine chosen last is chosen next time.
        QList<int> engines;
        whenShown<app::WebSearchDialog>([&engines](app::WebSearchDialog *dialog) {
            engines = dialog->engines();
            dialog->reject();
        });
        action("webSearch")->trigger();
        QTRY_COMPARE(engines, QList<int>{4});
        QCOMPARE(web.urls.size(), 1);
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
    }

    // File > Rename... (F2) and New folder... on the disk (pInputQuery
    // and unitinput): never over an existing item; the new name selected.
    // Tools > Keyfiles and passwords (PeaZip's FormKF).
    void keyTools()
    {
        bool shown = false;
        whenShown<app::KeyToolsDialog>([&shown](app::KeyToolsDialog *dialog) {
            shown = true;
            dialog->reject();
        });
        action("keyTools")->trigger();
        QTRY_VERIFY(shown);
    }

    // Edit > Copy paths (PeaZip's copypaths): the selected items' paths,
    // shown to copy; in an archive, where it is first.
    void copyPaths()
    {
        const QString folder = m_tmp.filePath(QStringLiteral("paths"));
        QVERIFY(QDir().mkpath(folder + QStringLiteral("/sub")));
        writeFile(folder + QStringLiteral("/a.txt"), "a");
        m_window->navigate(diskLocation(folder));
        QTRY_VERIFY(rowNamed(QStringLiteral("a.txt")).isValid() && rowNamed(QStringLiteral("sub")).isValid());
        m_view->selectAll();
        QString shown;
        whenShown<app::PathsDialog>([&shown](app::PathsDialog *dialog) {
            shown = dialog->findChild<QPlainTextEdit *>(QStringLiteral("paths"))->toPlainText();
            dialog->findChild<QPushButton *>(QStringLiteral("copy"))->click();
            dialog->reject();
        });
        action("copyPaths")->trigger();
        QTRY_VERIFY(!shown.isEmpty());
        QStringList lines = shown.split(QLatin1Char('\n'));
        lines.sort();
        QCOMPARE(lines, (QStringList{folder + QStringLiteral("/a.txt"), folder + QStringLiteral("/sub/")}));
        QCOMPARE(QGuiApplication::clipboard()->text(), shown);

        // In an archive, nothing selected: the place.
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QTRY_VERIFY(m_view->model()->rowCount(m_view->rootIndex()) > 0);
        m_view->clearSelection();
        shown.clear();
        whenShown<app::PathsDialog>([&shown](app::PathsDialog *dialog) {
            shown = dialog->findChild<QPlainTextEdit *>(QStringLiteral("paths"))->toPlainText();
            dialog->reject();
        });
        action("copyPaths")->trigger();
        QTRY_VERIFY(!shown.isEmpty());
        QCOMPARE(shown, m_window->findChild<QLineEdit *>(QStringLiteral("addressBar"))->text());
        // One item: the archive, a blank line, its path inside.
        m_view->selectionModel()->select(rowNamed(QStringLiteral("b.txt")),
                                         QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        shown.clear();
        whenShown<app::PathsDialog>([&shown](app::PathsDialog *dialog) {
            shown = dialog->findChild<QPlainTextEdit *>(QStringLiteral("paths"))->toPlainText();
            dialog->reject();
        });
        action("copyPaths")->trigger();
        QTRY_VERIFY(!shown.isEmpty());
        QCOMPARE(shown.split(QLatin1Char('\n')),
                 (QStringList{m_window->findChild<QLineEdit *>(QStringLiteral("addressBar"))->text(), QString(),
                              QStringLiteral("b.txt")}));
    }

    void renameAndNewFolder()
    {
        const QString folder = m_tmp.filePath(QStringLiteral("rename"));
        writeFile(folder + QStringLiteral("/old.txt"), "old");
        writeFile(folder + QStringLiteral("/taken.txt"), "taken");
        m_window->navigate(diskLocation(folder));
        QTRY_VERIFY(rowNamed(QStringLiteral("old.txt")).isValid());
        m_view->setCurrentIndex(rowNamed(QStringLiteral("old.txt")));
        QVERIFY(action("rename")->isEnabled());
        // The selected item, one only: not the current row when it is not
        // selected.
        m_view->selectionModel()->select(rowNamed(QStringLiteral("old.txt")),
                                         QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
        QVERIFY(!action("rename")->isEnabled());
        m_view->selectAll();
        QVERIFY(!action("rename")->isEnabled());
        m_view->setCurrentIndex(rowNamed(QStringLiteral("old.txt")));
        QVERIFY(action("rename")->isEnabled());
        // F2 in the list.
        bool asked = false;
        whenShown<app::InputDialog>([&asked](app::InputDialog *dialog) {
            asked = dialog->findChild<QLineEdit *>(QStringLiteral("text"))->text() == QStringLiteral("old.txt");
            dialog->reject();
        });
        // Shortcuts reach the active window only.
        m_window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        m_view->setFocus();
        m_view->selectionModel()->select(rowNamed(QStringLiteral("old.txt")),
                                         QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QCOMPARE(selectedNames(), QStringList{QStringLiteral("old.txt")});
        QTest::keyClick(m_view, Qt::Key_F2);
        QTRY_VERIFY(asked);
        const auto renameTo = [this](const QString &name) {
            whenShown<app::InputDialog>([name](app::InputDialog *dialog) {
                dialog->findChild<QLineEdit *>(QStringLiteral("text"))->setText(name);
                dialog->accept();
            });
            action("rename")->trigger();
        };
        QString warned;
        whenShown<QMessageBox>([&warned](QMessageBox *box) {
            warned = box->text();
            box->accept();
        });
        renameTo(QStringLiteral("taken.txt"));
        QTRY_VERIFY(warned.contains(QStringLiteral("taken.txt")));
        QCOMPARE(testsupport::readFile(folder + QStringLiteral("/taken.txt")), QByteArray("taken"));
        QVERIFY(QFile::exists(folder + QStringLiteral("/old.txt")));

        renameTo(QStringLiteral("new name.txt"));
        QTRY_VERIFY(QFile::exists(folder + QStringLiteral("/new name.txt")));
        QVERIFY(!QFile::exists(folder + QStringLiteral("/old.txt")));
        QTRY_COMPARE(selectedNames(), QStringList{QStringLiteral("new name.txt")});

        whenShown<app::InputDialog>([](app::InputDialog *dialog) {
            dialog->findChild<QLineEdit *>(QStringLiteral("text"))->setText(QStringLiteral("made"));
            dialog->accept();
        });
        action("newFolder")->trigger();
        QTRY_VERIFY(QFileInfo(folder + QStringLiteral("/made")).isDir());
        QTRY_COMPARE(selectedNames(), QStringList{QStringLiteral("made")});

        // Not inside archives (yet).
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QVERIFY(!action("rename")->isEnabled());
        QVERIFY(!action("newFolder")->isEnabled());
    }

    // Tools > Images (PeaZip's image tools): on the selected images,
    // replacing them or beside them, as asked; other files left alone.
    void imageTools()
    {
        const QString folder = m_tmp.filePath(QStringLiteral("images"));
        QVERIFY(QDir().mkpath(folder));
        QImage image(40, 20, QImage::Format_RGB32);
        image.fill(Qt::white);
        QVERIFY(image.save(folder + QStringLiteral("/a.png")));
        QVERIFY(image.save(folder + QStringLiteral("/b.jpg")));
        writeFile(folder + QStringLiteral("/notes.txt"), "text");
        m_window->navigate(diskLocation(folder));
        QTRY_VERIFY(rowNamed(QStringLiteral("notes.txt")).isValid() && rowNamed(QStringLiteral("b.jpg")).isValid());
        m_view->selectAll();
        QVERIFY(action("rotateLeft")->isEnabled());
        // "Replace the originals?" No: new files beside them.
        const auto answer = [this](QMessageBox::StandardButton button) {
            whenShown<QMessageBox>([button](QMessageBox *box) { box->button(button)->click(); });
        };
        answer(QMessageBox::No);
        action("rotateLeft")->trigger();
        QTRY_VERIFY(QFile::exists(folder + QStringLiteral("/a - 1.png")));
        QTRY_VERIFY(QFile::exists(folder + QStringLiteral("/b - 1.jpg")));
        QCOMPARE(QImage(folder + QStringLiteral("/a - 1.png")).size(), QSize(20, 40));
        QCOMPARE(QImage(folder + QStringLiteral("/a.png")).size(), QSize(40, 20));
        QCOMPARE(testsupport::readFile(folder + QStringLiteral("/notes.txt")), QByteArray("text"));
        // Cancel: nothing.
        m_view->clearSelection();
        m_view->selectionModel()->select(rowNamed(QStringLiteral("a.png")),
                                         QItemSelectionModel::Select | QItemSelectionModel::Rows);
        bool asked = false;
        whenShown<QMessageBox>([&asked](QMessageBox *box) {
            asked = true;
            box->button(QMessageBox::Cancel)->click();
        });
        action("rotateRight")->trigger();
        QTRY_VERIFY(asked);
        QVERIFY(!QFile::exists(folder + QStringLiteral("/a - 2.png")));
        QCOMPARE(QImage(folder + QStringLiteral("/a.png")).size(), QSize(40, 20));

        // Resize, replacing: Yes.
        m_view->clearSelection();
        m_view->selectionModel()->select(rowNamed(QStringLiteral("a.png")),
                                         QItemSelectionModel::Select | QItemSelectionModel::Rows);
        whenShown<app::ImageResizeDialog>([this](app::ImageResizeDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("action"))->setCurrentIndex(1);
            dialog->findChild<QCheckBox *>(QStringLiteral("percent"))->setChecked(true);
            dialog->findChild<QSpinBox *>(QStringLiteral("width"))->setValue(50);
            whenShown<QMessageBox>([](QMessageBox *box) { box->button(QMessageBox::Yes)->click(); });
            dialog->accept();
        });
        action("resizeImages")->trigger();
        QTRY_COMPARE(QImage(folder + QStringLiteral("/a.png")).size(), QSize(20, 10));

        // Crop, replacing.
        whenShown<app::ImageCropDialog>([this](app::ImageCropDialog *dialog) {
            dialog->findChild<QSpinBox *>(QStringLiteral("top"))->setValue(2);
            dialog->findChild<QSpinBox *>(QStringLiteral("left"))->setValue(5);
            dialog->findChild<QCheckBox *>(QStringLiteral("percent"))->setChecked(false);
            whenShown<QMessageBox>([](QMessageBox *box) { box->button(QMessageBox::Yes)->click(); });
            dialog->accept();
        });
        action("cropImages")->trigger();
        QTRY_COMPARE(QImage(folder + QStringLiteral("/a.png")).size(), QSize(15, 8));

        // Not on text files, or in archives.
        m_view->clearSelection();
        m_view->selectionModel()->select(rowNamed(QStringLiteral("notes.txt")),
                                         QItemSelectionModel::Select | QItemSelectionModel::Rows);
        QVERIFY(!action("rotateLeft")->isEnabled());
    }

    // Tools > Images > View (PeaZip's image viewer): the folder's images
    // in the list's order, from the current one.
    void viewImages()
    {
        const QString folder = m_tmp.filePath(QStringLiteral("viewing"));
        QVERIFY(QDir().mkpath(folder));
        QImage image(40, 20, QImage::Format_RGB32);
        image.fill(Qt::white);
        for (const char *name : {"a.png", "b.jpg", "c.png"})
            QVERIFY(image.save(folder + QLatin1Char('/') + QLatin1String(name)));
        writeFile(folder + QStringLiteral("/notes.txt"), "text");
        m_window->navigate(diskLocation(folder));
        QTRY_VERIFY(rowNamed(QStringLiteral("notes.txt")).isValid() && rowNamed(QStringLiteral("c.png")).isValid());
        // Sorted by name (an earlier test may have sorted by another
        // column), as shown; the disk model sorts a moment later.
        m_view->sortByColumn(0, Qt::AscendingOrder);
        const auto shownOrder = [this]() {
            QStringList names;
            for (int row = 0; row < m_view->model()->rowCount(m_view->rootIndex()); ++row)
                names << m_view->model()->index(row, 0, m_view->rootIndex()).data().toString();
            return names;
        };
        QTRY_COMPARE(shownOrder(), (QStringList{QStringLiteral("a.png"), QStringLiteral("b.jpg"), QStringLiteral("c.png"),
                                                QStringLiteral("notes.txt")}));
        m_view->selectionModel()->setCurrentIndex(rowNamed(QStringLiteral("notes.txt")),
                                                  QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QVERIFY(!action("viewImages")->isEnabled());
        m_view->selectionModel()->setCurrentIndex(rowNamed(QStringLiteral("b.jpg")),
                                                  QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QVERIFY(action("viewImages")->isEnabled());
        action("viewImages")->trigger();
        app::ImageViewer *viewer = nullptr;
        QTRY_VERIFY((viewer = m_window->findChild<app::ImageViewer *>()) && viewer->isVisible());
        QCOMPARE(viewer->currentImage(), folder + QStringLiteral("/b.jpg"));
        QTest::keyClick(viewer, Qt::Key_Right);
        QCOMPARE(viewer->currentImage(), folder + QStringLiteral("/c.png"));
        QTest::keyClick(viewer, Qt::Key_Right); // Not the text file.
        QCOMPARE(viewer->currentImage(), folder + QStringLiteral("/c.png"));
        QTest::keyClick(viewer, Qt::Key_Home);
        QCOMPARE(viewer->currentImage(), folder + QStringLiteral("/a.png"));
        viewer->close();
    }

    void archiveInsideArchiveIsBrowsed()
    {
        const QString nested = m_tmp.filePath(QStringLiteral("nested.zip"));
        sevenZip({QStringLiteral("a"), QStringLiteral("-tzip"), nested, home("plain.7z")});
        m_window->openArchive(nested);
        QTRY_COMPARE(m_window->location(), archiveLocation(nested));
        activate(QStringLiteral("plain.7z"));
        QTRY_COMPARE(QFileInfo(m_window->location().archive).fileName(), QStringLiteral("plain.7z"));
        QVERIFY(m_window->location().archive != home("plain.7z"));
        QTRY_COMPARE(sortedNames(), (QStringList{"b.txt", "dir"}));
        QVERIFY(m_desktop.urls.isEmpty());

        // Extracting from it starts at home, not in the temporary folder
        // removed when CeaZip closes.
        QString offered;
        whenShown<QFileDialog>([&offered](QFileDialog *dialog) {
            offered = dialog->directory().absolutePath();
            dialog->reject();
        });
        action("extract")->trigger();
        QTRY_VERIFY(!offered.isEmpty());
        QCOMPARE(offered, m_home);
    }

    // Review finding: closing CeaZip removed files opened from archives
    // with any changes made to them, asking nothing (PeaZip asks).
    void changedOpenedFilesAreOfferedOnClose()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("b.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        const QString opened = m_desktop.urls.first().toLocalFile();
        activate(QStringLiteral("dir"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), QStringLiteral("dir")));
        activate(QStringLiteral("a.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 2);
        QTRY_VERIFY(!visibleTaskDialog());
        // b.txt edited; a.txt not.
        writeFile(opened, "edited\n");
        {
            QFile file(opened);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(10), QFileDevice::FileModificationTime));
        }
        // Cancel: the window stays.
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + QLatin1Char('\n') + box->informativeText();
            box->button(QMessageBox::Cancel)->click();
        });
        QVERIFY(!m_window->close());
        QVERIFY2(shown.contains(QStringLiteral("b.txt")) && !shown.contains(QStringLiteral("a.txt")), qPrintable(shown));
        QVERIFY(m_window->isVisible());
        QVERIFY(QFileInfo::exists(opened));
        // Saved: copied to the folder chosen, then closed.
        const QString kept = m_tmp.filePath(QStringLiteral("kept"));
        QVERIFY(QDir().mkpath(kept));
        whenShown<QMessageBox>([](QMessageBox *box) { box->button(QMessageBox::Save)->click(); });
        whenShown<QFileDialog>([&kept](QFileDialog *files) {
            files->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(kept);
            static_cast<QDialog *>(files)->accept();
        });
        QVERIFY(m_window->close());
        QCOMPARE(testsupport::readFile(kept + QStringLiteral("/b.txt")), QByteArray("edited\n"));
        QVERIFY(!QFileInfo::exists(kept + QStringLiteral("/a.txt")));
    }

    // Review finding: a crash or SIGTERM left plain copies of files opened
    // from encrypted archives in the cache for good. Folders no running
    // CeaZip holds are removed on start; but not with changes in them, which
    // the user is told of (review finding: they went without a word).
    void leftOpenedFoldersAreRemoved()
    {
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        // Left as a crash leaves them: copies of a folder in use.
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("b.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        const QString opened = m_desktop.urls.first().toLocalFile();
        const QString inUse = QFileInfo(opened).absolutePath().section(QLatin1Char('/'), 0, -2);
        QVERIFY(QFileInfo(inUse).fileName().startsWith(QStringLiteral("opened-")));
        const QString relative = opened.mid(inUse.size());
        auto leave = [&cache, &inUse](const QString &name) {
            const QString left = cache + QLatin1Char('/') + name;
            QProcess copy;
            copy.start(QStringLiteral("cp"), {QStringLiteral("-a"), inUse, left});
            QVERIFY(copy.waitForFinished(30000));
            QCOMPARE(copy.exitCode(), 0);
            QFile::remove(left + QStringLiteral("/.lock"));
        };
        leave(QStringLiteral("opened-left1"));
        leave(QStringLiteral("opened-edited1"));
        leave(QStringLiteral("opened-saved1"));
        writeFile(cache + QStringLiteral("/opened-edited1") + relative, "edited\n");
        writeFile(QFileInfo(cache + QStringLiteral("/opened-saved1") + relative).absolutePath()
                      + QStringLiteral("/saved as.txt"),
                  "new\n");
        const QString held = cache + QStringLiteral("/opened-held1");
        writeFile(held + QStringLiteral("/1/mine.txt"), "mine\n");
        QLockFile lock(held + QStringLiteral("/.lock"));
        QVERIFY(lock.tryLock(0));
        const struct timeval old[2] = {{1700000000, 0}, {1700000000, 0}};
        for (const char *name : {"/opened-left1", "/opened-edited1", "/opened-saved1"})
            QCOMPARE(::utimes(QFile::encodeName(cache + QLatin1String(name)).constData(), old), 0);
        QString told;
        whenShown<QMessageBox>([&told](QMessageBox *box) {
            told = box->text() + QLatin1Char('\n') + box->informativeText();
            box->accept();
        });
        m_window.reset();
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        QTRY_VERIFY(!QFileInfo::exists(cache + QStringLiteral("/opened-left1")));
        QVERIFY(QFileInfo::exists(held + QStringLiteral("/1/mine.txt")));
        QCOMPARE(testsupport::readFile(cache + QStringLiteral("/opened-edited1") + relative), QByteArray("edited\n"));
        QVERIFY(QFileInfo::exists(cache + QStringLiteral("/opened-saved1") + relative));
        QTRY_VERIFY(!told.isEmpty());
        QVERIFY2(told.contains(cache + QStringLiteral("/opened-edited1"))
                     && told.contains(cache + QStringLiteral("/opened-saved1"))
                     && !told.contains(QStringLiteral("opened-left1")),
                 qPrintable(told));
        lock.unlock();
        QDir(held).removeRecursively();
        QDir(cache + QStringLiteral("/opened-edited1")).removeRecursively();
        QDir(cache + QStringLiteral("/opened-saved1")).removeRecursively();
    }

    // Review finding: a folder kept for its changed files was told of at
    // every start, and never removed. The notice offers to open it, to
    // delete it, or to keep it without telling again.
    void keptOpenedFoldersCanBeDeletedOrKept()
    {
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        // An opened file changed since (its manifest says otherwise).
        auto leave = [&cache](const QString &name) {
            const QString left = cache + QLatin1Char('/') + name;
            writeFile(left + QStringLiteral("/1/a.txt"), "edited\n");
            writeFile(left + QStringLiteral("/.manifest"), "0 1 1%2Fa.txt\n");
            const struct timeval old[2] = {{1700000000, 0}, {1700000000, 0}};
            [&]() { QCOMPARE(::utimes(QFile::encodeName(left).constData(), old), 0); }();
            return left;
        };
        auto restart = [this](const char *button, QString *told) {
            whenShown<QMessageBox>([button, told](QMessageBox *box) {
                *told = box->text() + QLatin1Char('\n') + box->informativeText();
                auto *chosen = box->findChild<QAbstractButton *>(QLatin1String(button));
                if (chosen)
                    chosen->click();
                else
                    box->reject();
            });
            m_window.reset();
            m_window = std::make_unique<app::MainWindow>(*m_settings);
            m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        };
        QString told;
        // Open folder: shown in CeaZip, and kept.
        const QString shown = leave(QStringLiteral("opened-show1"));
        restart("openKept", &told);
        QTRY_COMPARE(m_window->location(), core::diskLocation(shown));
        QVERIFY2(told.contains(shown), qPrintable(told));
        QVERIFY(QFileInfo::exists(shown + QStringLiteral("/1/a.txt")));
        QVERIFY(QDir(shown).removeRecursively());

        const QString deleted = leave(QStringLiteral("opened-delete1"));
        told.clear();
        restart("deleteKept", &told);
        QTRY_VERIFY(!QFileInfo::exists(deleted));
        QVERIFY2(told.contains(deleted), qPrintable(told));

        const QString kept = leave(QStringLiteral("opened-keep1"));
        told.clear();
        restart("keepKept", &told);
        QTRY_VERIFY(QFileInfo::exists(kept + QStringLiteral("/.kept")));
        QVERIFY2(told.contains(kept), qPrintable(told));
        // The next start leaves it, without a word.
        told.clear();
        restart("keepKept", &told);
        QTest::qWait(300);
        QVERIFY2(told.isEmpty(), qPrintable(told));
        QCOMPARE(testsupport::readFile(kept + QStringLiteral("/1/a.txt")), QByteArray("edited\n"));
        QVERIFY(QDir(kept).removeRecursively());
    }

    // Review finding: a crash while a file was being opened, before its
    // manifest line was written, kept its plain copy for good, told of as
    // changed. Never shown to the user, it goes like the rest.
    void interruptedOpensAreRemoved()
    {
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const QString bare = cache + QStringLiteral("/opened-bare1");
        writeFile(bare + QStringLiteral("/1/secret.txt"), "secret\n");
        // One file opened, a second one being opened.
        const QString second = cache + QStringLiteral("/opened-second1");
        writeFile(second + QStringLiteral("/1/a.txt"), "a\n");
        const QFileInfo first(second + QStringLiteral("/1/a.txt"));
        writeFile(second + QStringLiteral("/.manifest"),
                  QByteArray::number(first.lastModified().toMSecsSinceEpoch()) + " 2 1%2Fa.txt\n");
        writeFile(second + QStringLiteral("/2/secret.txt"), "secret\n");
        // This version makes its lock with the folder: a folder without a
        // manifest is a broken-off opening only with one (here stale).
        writeFile(bare + QStringLiteral("/.lock"), "");
        writeFile(second + QStringLiteral("/.lock"), "");
        const struct timeval old[2] = {{1700000000, 0}, {1700000000, 0}};
        QCOMPARE(::utimes(QFile::encodeName(bare + QStringLiteral("/.lock")).constData(), old), 0);
        QCOMPARE(::utimes(QFile::encodeName(second + QStringLiteral("/.lock")).constData(), old), 0);
        QCOMPARE(::utimes(QFile::encodeName(bare).constData(), old), 0);
        QCOMPARE(::utimes(QFile::encodeName(second).constData(), old), 0);
        QString told;
        whenShown<QMessageBox>([&told](QMessageBox *box) {
            told = box->text() + QLatin1Char('\n') + box->informativeText();
            box->reject();
        });
        m_window.reset();
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        QTRY_VERIFY(!QFileInfo::exists(bare));
        QTRY_VERIFY(!QFileInfo::exists(second));
        QTest::qWait(100);
        QVERIFY2(told.isEmpty(), qPrintable(told));
    }

    // Review finding: a folder left by a CeaZip from before manifests and
    // locks (no .lock, no .manifest) was deleted on the first start of this
    // version, with any files edited in it. It is kept, and offered as
    // those with changes are.
    void foldersFromOlderVersionsAreOffered()
    {
        if (core::otherProcessNamed(QStringLiteral("ceazip")))
            QSKIP("A CeaZip runs on this machine: folders from older ones are left alone");
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const QString older = cache + QStringLiteral("/opened-older1");
        writeFile(older + QStringLiteral("/notes.txt"), "edited\n");
        const struct timeval old[2] = {{1700000000, 0}, {1700000000, 0}};
        QCOMPARE(::utimes(QFile::encodeName(older).constData(), old), 0);
        QString told;
        QString details;
        whenShown<QMessageBox>([&told, &details](QMessageBox *box) {
            told = box->text() + QLatin1Char('\n') + box->informativeText();
            details = box->detailedText();
            box->reject();
        });
        m_window.reset();
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        QTRY_VERIFY(!told.isEmpty());
        QVERIFY2(told.contains(older), qPrintable(told));
        QVERIFY2(details.contains(older + QStringLiteral("/notes.txt")), qPrintable(details));
        QCOMPARE(testsupport::readFile(older + QStringLiteral("/notes.txt")), QByteArray("edited\n"));
        // Still taken for an older one's next time: no lock left in it.
        QVERIFY(!QFileInfo::exists(older + QStringLiteral("/.lock")));
        QVERIFY(QDir(older).removeRecursively());
    }

    // Review finding: an older CeaZip takes no lock on its folder, so one
    // still running (or a program it opened a file with) may be using a
    // folder offered as left: Delete took the files from under it. Such a
    // folder is neither offered nor removed while a program has a file in
    // it open, or while a CeaZip runs; nor deleted if one has since.
    void olderFoldersInUseAreLeft()
    {
        if (core::otherProcessNamed(QStringLiteral("ceazip")))
            QSKIP("A CeaZip runs on this machine: folders from older ones are left alone");
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const QString older = cache + QStringLiteral("/opened-busy1");
        const QString held = older + QStringLiteral("/1/notes.txt");
        const QString empty = cache + QStringLiteral("/opened-busy2");
        auto removeFolders = qScopeGuard([&older, &empty]() {
            QDir(older).removeRecursively();
            QDir(empty).removeRecursively();
        });
        writeFile(held, "edited\n");
        const struct timeval old[2] = {{1700000000, 0}, {1700000000, 0}};
        QCOMPARE(::utimes(QFile::encodeName(older).constData(), old), 0);
        // The message box shown, but except.
        auto shownBox = [](const QMessageBox *except) -> QMessageBox * {
            const QWidgetList widgets = QApplication::topLevelWidgets();
            for (QWidget *widget : widgets) {
                auto *box = qobject_cast<QMessageBox *>(widget);
                if (box && box != except && box->isVisible())
                    return box;
            }
            return nullptr;
        };
        auto restart = [this]() {
            m_window.reset();
            m_window = std::make_unique<app::MainWindow>(*m_settings);
            m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        };
        QProcess holder;
        QProcess ceazip;
        auto stop = qScopeGuard([&holder, &ceazip]() {
            for (QProcess *process : {&holder, &ceazip}) {
                process->kill();
                process->waitForFinished();
            }
        });
        auto startHolder = [&holder, &held]() {
            holder.start(QStringLiteral("sh"), {QStringLiteral("-c"),
                                                QStringLiteral("exec 3<\"$1\" && echo ready && exec sleep 300"),
                                                QStringLiteral("sh"), held});
            return holder.waitForReadyRead(30000) && holder.readAllStandardOutput() == "ready\n";
        };

        // A file in it held open: left, without a word.
        QVERIFY(startHolder());
        restart();
        QTest::qWait(300);
        QVERIFY(!shownBox(nullptr));
        QVERIFY(QFileInfo::exists(held));
        holder.kill();
        QVERIFY(holder.waitForFinished());

        // A CeaZip running (one named so): both left, an empty one too.
        QVERIFY(QDir().mkpath(empty));
        QCOMPARE(::utimes(QFile::encodeName(empty).constData(), old), 0);
        const QString program = m_tmp.filePath(QStringLiteral("other/ceazip"));
        QVERIFY(QDir().mkpath(QFileInfo(program).absolutePath()));
        QVERIFY(QFile::copy(QStandardPaths::findExecutable(QStringLiteral("sleep")), program));
        ceazip.start(program, {QStringLiteral("300")});
        QVERIFY(ceazip.waitForStarted(30000));
        QTRY_VERIFY_WITH_TIMEOUT(core::otherProcessNamed(QStringLiteral("ceazip")), 10000);
        restart();
        QTest::qWait(300);
        QVERIFY(!shownBox(nullptr));
        QVERIFY(QFileInfo::exists(held));
        QVERIFY(QFileInfo::exists(empty));
        ceazip.kill();
        QVERIFY(ceazip.waitForFinished());

        // Neither: offered (the empty one removed). Held open again while
        // the notice is up: Delete leaves it, and says so.
        restart();
        QPointer<QMessageBox> notice;
        QTRY_VERIFY((notice = shownBox(nullptr)));
        QVERIFY2(notice->informativeText().contains(older), qPrintable(notice->informativeText()));
        QVERIFY(!QFileInfo::exists(empty));
        QVERIFY(startHolder());
        QString told;
        QTimer answer;
        answer.setInterval(20);
        connect(&answer, &QTimer::timeout, this, [&answer, &told, &notice, &shownBox]() {
            if (QMessageBox *box = shownBox(notice)) {
                answer.stop();
                told = box->text();
                box->accept();
            }
        });
        answer.start();
        notice->findChild<QAbstractButton *>(QStringLiteral("deleteKept"))->click();
        QTRY_VERIFY(!told.isEmpty());
        QVERIFY2(told.contains(older), qPrintable(told));
        QVERIFY(QFileInfo::exists(held));
        holder.kill();
        QVERIFY(holder.waitForFinished());

        // Not in use since: Delete deletes it.
        restart();
        QTRY_VERIFY((notice = shownBox(nullptr)));
        notice->findChild<QAbstractButton *>(QStringLiteral("deleteKept"))->click();
        QTRY_VERIFY(!QFileInfo::exists(older));
    }

    // Held by another CeaZip, running: kept, however old its lock (QLockFile
    // calls locks over 30 seconds old stale).
    void foldersHeldByAnotherProcessAreKept()
    {
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const QString held = cache + QStringLiteral("/opened-other1");
        QVERIFY(QDir().mkpath(held + QStringLiteral("/1")));
        // A lock as QLockFile writes it (pid, name, host), held with flock
        // by that process, 2 minutes old.
        QProcess other;
        other.setWorkingDirectory(held);
        other.start(QStringLiteral("sh"),
                    {QStringLiteral("-c"),
                     QStringLiteral("exec 9>>.lock && flock -n 9 && printf '%s\\n\\n\\n' $$ >&9 && "
                                    "touch -d '2 minutes ago' .lock . && echo ready && exec sleep 300")});
        QVERIFY(other.waitForReadyRead(30000));
        QCOMPARE(other.readAllStandardOutput(), QByteArray("ready\n"));
        QVERIFY(QFileInfo(held + QStringLiteral("/.lock")).lastModified().secsTo(QDateTime::currentDateTime()) > 60);
        m_window.reset();
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        QTest::qWait(100);
        QVERIFY(QFileInfo::exists(held + QStringLiteral("/1")));
        other.kill();
        other.waitForFinished();
        QDir(held).removeRecursively();
    }

    // Review finding: a file saved beside an opened one (Save As into its
    // temporary folder) was not offered on closing: it went with the folder.
    void filesSavedBesideOpenedOnesAreOffered()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("b.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        const QString folder = QFileInfo(m_desktop.urls.first().toLocalFile()).absolutePath();
        writeFile(folder + QStringLiteral("/saved as.txt"), "saved\n");
        // An editor's swap file is no file of the user's.
        writeFile(folder + QStringLiteral("/.b.txt.swp"), "swap\n");
        QString shown;
        const QString kept = m_tmp.filePath(QStringLiteral("kept-beside"));
        QVERIFY(QDir().mkpath(kept));
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + QLatin1Char('\n') + box->informativeText();
            box->button(QMessageBox::Save)->click();
        });
        whenShown<QFileDialog>([&kept](QFileDialog *files) {
            files->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(kept);
            static_cast<QDialog *>(files)->accept();
        });
        QVERIFY(m_window->close());
        QVERIFY2(shown.contains(QStringLiteral("saved as.txt")) && !shown.contains(QStringLiteral("b.txt")),
                 qPrintable(shown));
        QCOMPARE(testsupport::readFile(kept + QStringLiteral("/saved as.txt")), QByteArray("saved\n"));
        QVERIFY(!QFileInfo::exists(kept + QStringLiteral("/.b.txt.swp")));
    }

    // Review finding: files in hidden folders, editors' backups, and what
    // CeaZip itself extracted there were offered on closing as saved there.
    void backupsAndOwnExtractionsAreNotOffered()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("b.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        const QString folder = QFileInfo(m_desktop.urls.first().toLocalFile()).absolutePath();
        writeFile(folder + QStringLiteral("/saved as.txt"), "saved\n");
        for (const char *name : {"/.git/config", "/b.txt~", "/b.txt.bak", "/b.txt.orig", "/#b.txt#"})
            writeFile(folder + QLatin1String(name), "backup\n");
        // The archive extracted there by CeaZip.
        m_window->extractArchive(folder, false);
        QTRY_VERIFY_WITH_TIMEOUT(taskFinished(), 30000);
        visibleTaskDialog()->reject();
        QVERIFY(QFileInfo::exists(folder + QStringLiteral("/plain/dir/a.txt")));
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + QLatin1Char('\n') + box->informativeText();
            box->button(QMessageBox::Discard)->click();
        });
        QVERIFY(m_window->close());
        QVERIFY2(shown.contains(QStringLiteral("saved as.txt")), qPrintable(shown));
        for (const char *name : {"config", "b.txt~", ".bak", ".orig", "#b.txt#", "a.txt", "c d.txt"})
            QVERIFY2(!shown.contains(QLatin1String(name)), qPrintable(shown));
    }

    // A hidden file opened and changed is offered too: only hidden ones
    // saved beside (editors' swap files) are not.
    void changedHiddenOpenedFileIsOffered()
    {
        const QString src = m_tmp.filePath(QStringLiteral("hidden-src"));
        writeFile(src + QStringLiteral("/.config"), "a=1\n");
        sevenZip({QStringLiteral("a"), home("dotfile.7z"), src + QStringLiteral("/.config")});
        m_window->openArchive(home("dotfile.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("dotfile.7z")));
        activate(QStringLiteral(".config"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        writeFile(m_desktop.urls.first().toLocalFile(), "a=2, longer\n");
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + QLatin1Char('\n') + box->informativeText();
            box->button(QMessageBox::Discard)->click();
        });
        QVERIFY(m_window->close());
        QVERIFY2(shown.contains(QStringLiteral(".config")), qPrintable(shown));
        QFile::remove(home("dotfile.7z"));
    }

    // Review finding: zpaq keeps paths, so a file opened from .config/x.ini
    // is in a hidden folder CeaZip made: a file saved beside it was neither
    // offered nor kept. Only hidden folders made since are left out.
    void filesSavedInExtractedHiddenFoldersAreOffered()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("zpaq"));
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("zpaq is not installed");
            QSKIP("zpaq is not installed");
        }
        const QString src = m_tmp.filePath(QStringLiteral("dotted"));
        writeFile(src + QStringLiteral("/.config/x.ini"), "a=1\n");
        const QString archive = home("dotted.zpaq");
        QProcess zpaq;
        zpaq.setWorkingDirectory(src);
        zpaq.start(program, {QStringLiteral("a"), archive, QStringLiteral(".config/x.ini")});
        QVERIFY(zpaq.waitForFinished(60000));
        QCOMPARE(zpaq.exitCode(), 0);
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->location(), archiveLocation(archive));
        flatAction()->setChecked(true);
        activate(QStringLiteral(".config/x.ini"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        const QString opened = m_desktop.urls.first().toLocalFile();
        QVERIFY2(opened.endsWith(QStringLiteral("/.config/x.ini")), qPrintable(opened));
        const QString folder = QFileInfo(opened).absolutePath();
        writeFile(folder + QStringLiteral("/y.ini"), "b=2\n");
        // Still not: an editor's swap file, nor a hidden folder made there.
        writeFile(folder + QStringLiteral("/.y.ini.swp"), "swap\n");
        writeFile(folder + QStringLiteral("/.cache/made.txt"), "made\n");
        writeFile(QFileInfo(folder).absolutePath() + QStringLiteral("/.git/config.txt"), "git\n");
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + QLatin1Char('\n') + box->informativeText();
            box->button(QMessageBox::Discard)->click();
        });
        QVERIFY(m_window->close());
        QVERIFY2(shown.contains(QStringLiteral("y.ini")), qPrintable(shown));
        for (const char *name : {"x.ini", "swp", "made.txt", "config.txt"})
            QVERIFY2(!shown.contains(QLatin1String(name)), qPrintable(shown));
        QFile::remove(archive);
    }

    // Review finding: Restart (a new language), then Cancel when asked about
    // changed files, left two CeaZips running: the new one was started
    // first. Asked before; nothing starts on Cancel, and closing does not ask
    // again once answered.
    void restartAsksAboutChangedFilesFirst()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("b.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        writeFile(m_desktop.urls.first().toLocalFile(), "edited, longer\n");
        QSignalSpy restart(m_window.get(), &app::MainWindow::restartRequested);
        auto *menu = m_window->findChild<QMenu *>(QStringLiteral("languageMenu"));
        QAction *testish = nullptr;
        QAction *english = nullptr;
        for (QAction *action : menu->actions()) {
            testish = action->text() == QStringLiteral("Testish") ? action : testish;
            english = action->data().toString() == QStringLiteral("default.txt") ? action : english;
        }
        QVERIFY(testish && english);
        auto answer = [this](QMessageBox::StandardButton second, QString *asked) {
            whenShown<QMessageBox>([this, second, asked](QMessageBox *box) {
                box->button(QMessageBox::Yes)->click();
                whenShown<QMessageBox>([second, asked](QMessageBox *changed) {
                    *asked = changed->text() + QLatin1Char('\n') + changed->informativeText();
                    changed->button(second)->click();
                });
            });
        };
        QString asked;
        answer(QMessageBox::Cancel, &asked);
        testish->trigger();
        QTRY_VERIFY(!asked.isEmpty());
        QVERIFY2(asked.contains(QStringLiteral("b.txt")), qPrintable(asked));
        QCOMPARE(restart.size(), 0);
        asked.clear();
        answer(QMessageBox::Discard, &asked);
        english->trigger();
        QTRY_COMPARE(restart.size(), 1);
        QVERIFY(!asked.isEmpty());
        // Answered: closing asks nothing more.
        bool askedAgain = false;
        whenShown<QMessageBox>([&askedAgain](QMessageBox *box) {
            askedAgain = true;
            box->button(QMessageBox::Cancel)->click();
        });
        QVERIFY(m_window->close());
        QVERIFY(!askedAgain);
    }

    // Review finding: Up at the root of an archive opened from another went
    // to the temporary folder it was extracted to; it goes back to the
    // archive it came from, as in PeaZip.
    void upFromNestedArchiveGoesBack()
    {
        const QString inner = m_tmp.filePath(QStringLiteral("inner.zip"));
        sevenZip({QStringLiteral("a"), inner, m_tmp.filePath(QStringLiteral("src/b.txt"))});
        const QString outer = home("outer.7z");
        sevenZip({QStringLiteral("a"), outer, inner, m_tmp.filePath(QStringLiteral("src/dir"))});
        m_window->openArchive(outer);
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
        activate(QStringLiteral("inner.zip"));
        QTRY_VERIFY(m_window->location().isInArchive() && m_window->location().archive.endsWith(QStringLiteral("/inner.zip"))
                    && m_window->location().archive != inner);
        QTRY_VERIFY(!visibleTaskDialog());
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
        QCOMPARE(m_view->currentIndex().data().toString(), QStringLiteral("inner.zip"));
    }

    // Up from it is a visit: Back returns to the inner archive, whose Up
    // still goes back to the outer one, and Forward to the outer one.
    void upFromNestedArchiveThenBackAndForward()
    {
        const QString inner = m_tmp.filePath(QStringLiteral("inner.zip"));
        sevenZip({QStringLiteral("a"), inner, m_tmp.filePath(QStringLiteral("src/b.txt"))});
        const QString outer = home("outer.7z");
        sevenZip({QStringLiteral("a"), outer, inner});
        m_window->openArchive(outer);
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
        activate(QStringLiteral("inner.zip"));
        QTRY_VERIFY(m_window->location().isInArchive() && m_window->location().archive.endsWith(QStringLiteral("/inner.zip")));
        QTRY_VERIFY(!visibleTaskDialog());
        const core::Location opened = m_window->location();
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
        m_window->goBack();
        QTRY_COMPARE(m_window->location(), opened);
        m_window->goForward();
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
        m_window->goBack();
        QTRY_COMPARE(m_window->location(), opened);
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
    }

    // Review finding: where an archive came from was kept under the path
    // it was extracted to, but looked up by its cleaned path: a zpaq entry
    // stored as "sub/./inner.zip" lost the way back.
    void upFromNestedArchiveWithUncleanPath()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("zpaq"));
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("zpaq is not installed");
            QSKIP("zpaq is not installed");
        }
        const QString dir = m_tmp.filePath(QStringLiteral("unclean"));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/sub")));
        sevenZip({QStringLiteral("a"), dir + QStringLiteral("/sub/inner.zip"),
                  m_tmp.filePath(QStringLiteral("src/b.txt"))});
        const QString outer = home("unclean.zpaq");
        QProcess zpaq;
        zpaq.setWorkingDirectory(dir);
        zpaq.start(program, {QStringLiteral("a"), outer, QStringLiteral("sub/./inner.zip")});
        QVERIFY(zpaq.waitForFinished(60000));
        QCOMPARE(zpaq.exitCode(), 0);
        m_window->openArchive(outer);
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
        flatAction()->setChecked(true);
        activate(QStringLiteral("sub/./inner.zip"));
        QTRY_VERIFY(m_window->location().isInArchive() && m_window->location().archive.endsWith(QStringLiteral("/inner.zip")));
        QTRY_VERIFY(!visibleTaskDialog());
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), archiveLocation(outer));
    }

    // Review finding: Copy all made no-break spaces in names plain ones,
    // naming files that are not there.
    void copyPathsKeepsNoBreakSpaces()
    {
        const QString line = QStringLiteral("/tmp/a\u00a0b.txt");
        app::PathsDialog dialog({line});
        dialog.findChild<QPushButton *>(QStringLiteral("copy"))->click();
        QCOMPARE(QGuiApplication::clipboard()->text(), line);
    }

    // Review finding: Ctrl+C and the text box's Copy (its context menu)
    // still made them plain.
    void copySelectedPathsKeepsNoBreakSpaces()
    {
        const QStringList lines{QStringLiteral("/tmp/a\u00a0b.txt"), QStringLiteral("/tmp/c\u00a0d.txt")};
        app::PathsDialog dialog(lines);
        auto *text = dialog.findChild<QPlainTextEdit *>(QStringLiteral("paths"));
        QVERIFY(text);
        text->selectAll();
        QGuiApplication::clipboard()->clear();
        QTest::keySequence(text, QKeySequence::Copy);
        QCOMPARE(QGuiApplication::clipboard()->text(), lines.join(QLatin1Char('\n')));
        QGuiApplication::clipboard()->clear();
        text->copy();
        QCOMPARE(QGuiApplication::clipboard()->text(), lines.join(QLatin1Char('\n')));
    }

    void restartWarnsAboutOpenedFiles()
    {
        // Their folder goes with this window: an editor showing one would
        // lose it, and any changes not saved elsewhere.
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("b.txt"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + QLatin1Char('\n') + box->informativeText();
            if (QAbstractButton *no = box->button(QMessageBox::No))
                no->click();
            else
                box->reject();
        });
        auto *menu = m_window->findChild<QMenu *>(QStringLiteral("languageMenu"));
        QAction *testish = nullptr;
        for (QAction *action : menu->actions())
            testish = action->text() == QStringLiteral("Testish") ? action : testish;
        QVERIFY(testish);
        testish->trigger();
        QVERIFY2(shown.contains(QStringLiteral("opened from archives")), qPrintable(shown));
    }

    void wrongPasswordAsksAgain()
    {
        // Names readable, contents encrypted: the password is asked on opening.
        const QString locked = m_tmp.filePath(QStringLiteral("locked.zip"));
        sevenZip({QStringLiteral("a"), QStringLiteral("-tzip"), QStringLiteral("-ppw"), locked,
                  m_tmp.filePath(QStringLiteral("src/b.txt"))});
        m_window->openArchive(locked);
        QTRY_COMPARE(m_window->location(), archiveLocation(locked));
        int asked = 0;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("wrong"), {}, {}});
            dialog->accept();
        });
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        });
        activate(QStringLiteral("b.txt *"));
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY2(shown.contains(QStringLiteral("Wrong password")), qPrintable(shown));
        QVERIFY(m_desktop.urls.isEmpty());
        if (app::TaskDialog *dialog = visibleTaskDialog())
            dialog->reject();
        QTRY_VERIFY(!visibleTaskDialog());

        // Asked again, not tried with the wrong one.
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        activate(QStringLiteral("b.txt *"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        QCOMPARE(asked, 2);
        QCOMPARE(testsupport::readFile(m_desktop.urls.first().toLocalFile()), QByteArray("world\n"));
    }

    void programsAreOpenedNotRun()
    {
        // Extracted without their executable bits, so the desktop opens
        // a script or a .desktop file rather than running it.
        const QString script = m_tmp.filePath(QStringLiteral("exec/run.sh"));
        writeFile(script, "#!/bin/sh\necho ran\n");
        QVERIFY(QFile::setPermissions(script, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                                  | QFile::ReadGroup | QFile::ExeGroup
                                                  | QFile::ReadOther | QFile::ExeOther));
        const QString archive = m_tmp.filePath(QStringLiteral("exec.7z"));
        sevenZip({QStringLiteral("a"), archive, script});
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->location(), archiveLocation(archive));
        activate(QStringLiteral("run.sh"));
        QTRY_COMPARE(m_desktop.urls.size(), 1);
        const QFileInfo opened(m_desktop.urls.first().toLocalFile());
        QVERIFY(opened.isFile());
        QVERIFY(!opened.isExecutable());
    }

    void peaArchiveIsBrowsed()
    {
        // Read by CeaZip; names relative to the first object's folder.
        const QString pea = home("data.pea");
        QVERIFY(QFile::copy(peaFixture("algo-SHA256.pea"), pea));
        m_window->openArchive(pea);
        QTRY_COMPARE(m_window->location(), archiveLocation(pea));
        QTRY_COMPARE(names(), QStringList{"in"});
        m_window->navigate(archiveLocation(pea, QStringLiteral("in/dir")));
        QTRY_COMPARE(sortedNames(), (QStringList{"b.txt", "empty", "noise.bin", "zero.txt"}));
        QVERIFY(QFile::remove(pea));
    }

    void peaArchiveIsTested()
    {
        const QString pea = home("tested.pea");
        QVERIFY(QFile::copy(peaFixture("best.pea"), pea));
        m_window->openArchive(pea);
        QTRY_COMPARE(m_window->location(), archiveLocation(pea));
        QTRY_VERIFY(!m_window->isReading());
        action("test")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(taskFinished()
                                     && taskDialogText().contains(QStringLiteral("Everything is OK")),
                                 20000);
        visibleTaskDialog()->reject();
        QTRY_VERIFY(!visibleTaskDialog());
        QVERIFY(QFile::remove(pea));
    }

    void peaArchiveIsExtracted()
    {
        // Into a folder named after it, as PeaZip; " - 1" when taken.
        const QString pea = home("whole.pea");
        QVERIFY(QFile::copy(peaFixture("fast.pea"), pea));
        const QString target = m_tmp.filePath(QStringLiteral("pea-out"));
        QVERIFY(QDir().mkpath(target + QStringLiteral("/whole")));
        m_window->openArchive(pea);
        QTRY_COMPARE(m_window->location(), archiveLocation(pea));
        QTRY_VERIFY(!m_window->isReading());
        m_window->extractArchive(target, false);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(target + QStringLiteral("/whole - 1/in/a.txt")).isFile(), 20000);
        QTRY_VERIFY(taskFinished() && taskDialogText().contains(QStringLiteral("Everything is OK")));
        visibleTaskDialog()->reject();
        QTRY_VERIFY(!visibleTaskDialog());
        QCOMPARE(testsupport::readFile(target + QStringLiteral("/whole - 1/in/dir/b.txt")), QByteArray("world\n"));
        // One file is not taken out alone.
        QString refused;
        whenShown<QMessageBox>([&refused](QMessageBox *box) {
            refused = box->text();
            box->accept();
        });
        m_view->selectionModel()->select(m_view->model()->index(0, 0, m_view->rootIndex()),
                                         QItemSelectionModel::Select | QItemSelectionModel::Rows);
        m_window->extractArchive(target, true);
        QTRY_VERIFY(!refused.isEmpty());
        QVERIFY(!QFileInfo::exists(target + QStringLiteral("/whole - 2")));
        QVERIFY(QFile::remove(pea));
    }

    void peaFilesAreExtractedWhole()
    {
        const QString pea = home("files.pea");
        QVERIFY(QFile::copy(peaFixture("store.pea"), pea));
        m_window->openArchive(pea);
        QTRY_COMPARE(m_window->location(), archiveLocation(pea));
        m_window->navigate(archiveLocation(pea, QStringLiteral("in0")));
        QTRY_VERIFY(names().contains(QStringLiteral("a.txt")));
        m_window->statusBar()->clearMessage();
        activate(QStringLiteral("a.txt"));
        QTest::qWait(100);
        QVERIFY(m_desktop.urls.isEmpty());
        QVERIFY(m_window->statusBar()->currentMessage().contains(QStringLiteral("a.txt")));
        QVERIFY(QFile::remove(pea));
    }

    void encryptedPeaAsksThePassword()
    {
        // Asked on opening (names are encrypted too), again when wrong;
        // then tested and extracted with it, not asked again.
        const QString pea = home("locked.pea");
        QVERIFY(QFile::copy(peaFixture("triats.pea"), pea));
        QStringList prompts;
        whenShown<app::PasswordDialog>([this, &prompts](app::PasswordDialog *dialog) {
            prompts << dialog->findChild<QLabel *>(QStringLiteral("prompt"))->text();
            whenShown<app::PasswordDialog>([&prompts](app::PasswordDialog *again) {
                prompts << again->findChild<QLabel *>(QStringLiteral("prompt"))->text();
                again->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
                again->accept();
            });
            dialog->setSecret(core::Secret{QStringLiteral("pW"), {}, {}});
            dialog->accept();
        });
        m_window->openArchive(pea);
        QTRY_COMPARE_WITH_TIMEOUT(m_window->location(), archiveLocation(pea), 20000);
        QTRY_COMPARE(names(), QStringList{"in0"});
        QCOMPARE(prompts.size(), 2);
        QVERIFY2(prompts.at(1).contains(QStringLiteral("Wrong password")), qPrintable(prompts.at(1)));

        action("test")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(taskFinished()
                                     && taskDialogText().contains(QStringLiteral("Everything is OK")),
                                 20000);
        visibleTaskDialog()->reject();
        QTRY_VERIFY(!visibleTaskDialog());

        const QString target = m_tmp.filePath(QStringLiteral("pea-locked-out"));
        QVERIFY(QDir().mkpath(target));
        m_window->extractArchive(target, false);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(target + QStringLiteral("/locked/in0/a.txt")).isFile(), 20000);
        QTRY_VERIFY(taskFinished() && taskDialogText().contains(QStringLiteral("Everything is OK")));
        visibleTaskDialog()->reject();
        QTRY_VERIFY(!visibleTaskDialog());
        QCOMPARE(testsupport::readFile(target + QStringLiteral("/locked/in0/dir/b.txt")), QByteArray("world\n"));
        QCOMPARE(prompts.size(), 2);
        QVERIFY(QFile::remove(pea));
    }

    void aceFilesAreExtractedFirst()
    {
        // unace cannot take one file out of an archive.
        const QString ace = m_tmp.filePath(QStringLiteral("one.ace"));
        writeFile(ace, testsupport::AceWriter::archive({{"a.txt", "a\n"}}));
        m_window->openArchive(ace);
        QTRY_COMPARE(m_window->location(), archiveLocation(ace));
        m_window->statusBar()->clearMessage();
        activate(QStringLiteral("a.txt"));
        QTest::qWait(100);
        QVERIFY(m_desktop.urls.isEmpty());
        QVERIFY(m_window->statusBar()->currentMessage().contains(QStringLiteral("a.txt")));
    }

    void failureIsReported()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("zstd")).isEmpty())
            QSKIP("zstd is not installed");
        const QString broken = m_tmp.filePath(QStringLiteral("broken.txt.zst"));
        writeFile(broken, "not compressed at all\n");
        m_window->openArchive(broken);
        QTRY_COMPARE(m_window->location(), archiveLocation(broken));
        activate(QStringLiteral("broken.txt"));
        // The task's window stays, with the tool's reason.
        QTRY_VERIFY(visibleTaskDialog() && taskDialogText().contains(QStringLiteral("zstd failed")));
        QVERIFY2(taskDialogText().contains(QStringLiteral("broken.txt.zst")),
                 qPrintable(taskDialogText()));
        QVERIFY(m_desktop.urls.isEmpty());
        visibleTaskDialog()->reject();
    }

    void droppedArchiveIsOpened()
    {
        QVERIFY(drop({home("plain.7z")}, m_view->viewport()));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
    }

    void droppedOnBookmarksBecomeBookmarks()
    {
        // Onto the bookmarks, shown in the side panel.
        m_window->findChild<QComboBox *>(QStringLiteral("sidePanelSelector"))->setCurrentIndex(0);
        QVERIFY(bookmarkList()->isVisible());
        QVERIFY(drop({home("folder"), home("plain.7z"), home("notes.txt")},
                     bookmarkList()->viewport()));
        // Folders and archives; a plain file is no place to go.
        QTRY_COMPARE(bookmarkList()->topLevelItemCount(), 2);
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QVERIFY(m_window->statusBar()->currentMessage().contains(QStringLiteral("notes.txt")));
    }

    void addressBarPassesFileDropsOn()
    {
        // File managers send the paths as text too, which the address bar
        // would paste; the drop is the window's.
        const QString before = m_address->text();
        QVERIFY(drop({home("plain.7z")}, m_address));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QVERIFY(!m_address->text().contains(QStringLiteral("file://")));
        QVERIFY(m_address->text() != before + QUrl::fromLocalFile(home("plain.7z")).toString());
    }

    void dropsAreCopiesNeverMoves()
    {
        // A file manager may delete what it was told was moved: CeaZip
        // only reads what is dropped, even when Shift asks for a move.
        const DropResult shifted = dropOn({home("plain.7z")}, m_view->viewport(),
                                          Qt::CopyAction | Qt::MoveAction, Qt::ShiftModifier);
        QVERIFY(shifted.dropped);
        QCOMPARE(shifted.action, Qt::CopyAction);
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        // A source that only moves is refused.
        QVERIFY(!dropOn({home("plain.7z")}, m_view->viewport(), Qt::MoveAction).entered);
    }

    void onlyFilesAreAccepted()
    {
        QMimeData web;
        web.setUrls({QUrl(QStringLiteral("https://example.com/a.zip"))});
        // Qt 6.4 has only the QPoint constructor, deprecated later.
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        QDragEnterEvent enter(QPoint(5, 5), Qt::CopyAction, &web, Qt::LeftButton, Qt::NoModifier);
        QT_WARNING_POP
        QApplication::sendEvent(m_window.get(), &enter);
        QVERIFY(!enter.isAccepted());
    }

    void cancelledPasswordStays()
    {
        bool asked = false;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            asked = true;
            dialog->reject();
        });
        m_window->openArchive(home("hidden.7z"));
        QTRY_VERIFY(asked);
        QTRY_VERIFY(!m_window->isReading());
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QCOMPARE(m_address->text(), m_home);
    }

    void navigatingWhilePasswordPromptIsOpen()
    {
        // Review finding: the finished listing's runner was deleted while
        // the prompt was open, and moving elsewhere then stopped it again.
        bool asked = false;
        whenShown<app::PasswordDialog>([this, &asked](app::PasswordDialog *dialog) {
            asked = true;
            QTest::qWait(100); // let deferred deletes run in the dialog's loop
            m_window->goUp();
            dialog->reject();
        });
        m_window->openArchive(home("hidden.7z"));
        QTRY_VERIFY(asked);
        QTRY_COMPARE(m_window->location(), diskLocation(m_tmp.path()));
        QVERIFY(!m_window->isReading());
    }

    void flatViewMovesWithoutRebuildingTheList()
    {
        // Review finding: in flat view every move rebuilt (and re-sorted)
        // the whole list, though its rows do not change.
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        action("flatView")->trigger();
        QCOMPARE(names().size(), 4);
        QSignalSpy resets(m_view->model(), &QAbstractItemModel::modelReset);
        m_window->navigate(archiveLocation(home("plain.7z"), "dir"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), "dir"));
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QCOMPARE(resets.size(), 0);
        QCOMPARE(names().size(), 4);
        // Back to browsing shows the folder of the location.
        m_window->navigate(archiveLocation(home("plain.7z"), "dir"));
        action("flatView")->trigger();
        QCOMPARE(sortedNames(), (QStringList{"a.txt", "c d.txt"}));
    }

    void navigatingAwayCancelsReading()
    {
        bool asked = false;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            asked = true;
            dialog->reject();
        });
        m_window->openArchive(home("hidden.7z"));
        QVERIFY(m_window->isReading());
        m_window->goUp();
        QVERIFY(!m_window->isReading());
        QTRY_COMPARE(m_window->location(), diskLocation(m_tmp.path()));
        // The cancelled listing's result, if any, is ignored.
        QTest::qWait(500);
        QVERIFY(!asked);
        QCOMPARE(m_window->location(), diskLocation(m_tmp.path()));
    }

    void movingInsideArchiveNeedsNo7z()
    {
        QVERIFY(QFile::copy(home("plain.7z"), home("moving.7z")));
        m_window->openArchive(home("moving.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("moving.7z")));
        QVERIFY(QFile::rename(home("moving.7z"), home("moved.7z")));
        bool warned = false;
        whenShown<QMessageBox>([&warned](QMessageBox *box) {
            warned = true;
            box->accept();
        });
        activate(QStringLiteral("dir"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("moving.7z"), "dir"));
        QCOMPARE(sortedNames(), (QStringList{"a.txt", "c d.txt"}));
        QTest::qWait(100);
        QVERIFY(!warned);
        QFile::remove(home("moved.7z"));
    }

    void reenteringUsesCachedPassword()
    {
        int asked = 0;
        whenShown<app::PasswordDialog>([this, &asked](app::PasswordDialog *dialog) {
            ++asked;
            // Any later prompt is a failure: answer it so the test ends.
            whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *again) {
                ++asked;
                again->reject();
            });
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        m_window->openArchive(home("hidden.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("hidden.7z")));
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), diskLocation(m_home));
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->reject();
        });
        m_window->goBack();
        QTRY_COMPARE(m_window->location(), archiveLocation(home("hidden.7z")));
        // Encrypted items carry PeaZip's " *" mark.
        QCOMPARE(sortedNames(), (QStringList{"b.txt *", "dir"}));
        QTest::qWait(100);
        QCOMPARE(asked, 1);
    }

    void changedArchiveIsListedAgain()
    {
        QVERIFY(QFile::copy(home("plain.7z"), home("changing.7z")));
        m_window->openArchive(home("changing.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("changing.7z")));
        m_window->goUp();
        QTRY_COMPARE(m_window->location(), diskLocation(m_home));
        sevenZip({QStringLiteral("a"), home("changing.7z"),
                  m_tmp.filePath(QStringLiteral("src/new.txt"))});
        m_window->goBack();
        QTRY_COMPARE(m_window->location(), archiveLocation(home("changing.7z")));
        QTRY_VERIFY(names().contains(QStringLiteral("new.txt")));
        QFile::remove(home("changing.7z"));
    }

    void unreadableFolderIsRefused()
    {
        if (::geteuid() == 0)
            QSKIP("root can read any folder");
        m_window->statusBar()->clearMessage();
        activate(QStringLiteral("locked"));
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QVERIFY(m_window->statusBar()->currentMessage().contains(QStringLiteral("locked")));
    }

    void currentFolderDeletedGoesToParent()
    {
        QVERIFY(QDir().mkpath(home("doomed/inner")));
        m_window->navigate(diskLocation(home("doomed/inner")));
        QTRY_COMPARE(m_window->location(), diskLocation(home("doomed/inner")));
        QVERIFY(QDir(home("doomed/inner")).removeRecursively());
        QTRY_COMPARE(m_window->location(), diskLocation(home("doomed")));
        QDir(home("doomed")).removeRecursively();
    }

    void refusedTreeClickKeepsTreeHere()
    {
        if (::geteuid() == 0)
            QSKIP("root can read any folder");
        QTRY_VERIFY(treeModel()->index(home("locked")).isValid());
        const QModelIndex locked = treeModel()->index(home("locked"));
        tree()->setCurrentIndex(locked);
        emit tree()->clicked(locked);
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QCOMPARE(tree()->currentIndex(), treeModel()->index(m_home));
    }

    void leavingArchiveClearsItsStatus()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QVERIFY(!m_window->statusBar()->currentMessage().isEmpty());
        m_window->goUp();
        QCOMPARE(m_window->statusBar()->currentMessage(), QString());
    }

    void cancelledReadingClearsItsStatus()
    {
        m_window->openArchive(home("plain.7z"));
        QVERIFY(m_window->isReading());
        m_window->navigate(diskLocation(home("folder")));
        QCOMPARE(m_window->location(), diskLocation(home("folder")));
        QVERIFY(!m_window->statusBar()->currentMessage().startsWith(QStringLiteral("Reading")));
    }

    void startPlaceHasNoBack()
    {
        m_window->showTarget(core::Target{diskLocation(home("folder")), QString()});
        QCOMPARE(m_window->location(), diskLocation(home("folder")));
        QVERIFY(!m_window->findChild<QAction *>(QStringLiteral("back"))->isEnabled());
    }

    void backSkipsDeletedPlace()
    {
        QVERIFY(QDir().mkpath(home("gone")));
        m_window->navigate(diskLocation(home("folder")));
        m_window->navigate(diskLocation(home("gone")));
        m_window->navigate(diskLocation(m_home));
        QVERIFY(QDir().rmdir(home("gone")));
        m_window->goBack();
        QCOMPARE(m_window->location(), diskLocation(m_home));
        m_window->goBack();
        QCOMPARE(m_window->location(), diskLocation(home("folder")));
    }

    void refreshReadsArchiveAgain()
    {
        QVERIFY(QFile::copy(home("plain.7z"), home("refreshing.7z")));
        m_window->openArchive(home("refreshing.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("refreshing.7z")));
        sevenZip({QStringLiteral("a"), home("refreshing.7z"),
                  m_tmp.filePath(QStringLiteral("src/new.txt"))});
        auto *refresh = m_window->findChild<QAction *>(QStringLiteral("refresh"));
        QVERIFY(refresh);
        QCOMPARE(refresh->shortcut(), QKeySequence(QKeySequence::Refresh));
        refresh->trigger();
        QTRY_VERIFY(names().contains(QStringLiteral("new.txt")));
        QCOMPARE(m_window->location(), archiveLocation(home("refreshing.7z")));
        // Refreshing is no move: Back still leads home.
        m_window->goBack();
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QFile::remove(home("refreshing.7z"));
    }

    void refreshRereadsFolderWithoutChangeNotices()
    {
        // As on network shares, where the disk reports no changes.
        auto *disk = m_window->findChild<QFileSystemModel *>(QStringLiteral("diskModel"));
        QVERIFY(disk);
        disk->setOption(QFileSystemModel::DontWatchForChanges);
        m_window->navigate(diskLocation(home("folder")));
        QTRY_VERIFY(names().contains(QStringLiteral("inner")));
        writeFile(home("folder/late.txt"), "late\n");
        QTest::qWait(200);
        QVERIFY(!names().contains(QStringLiteral("late.txt")));
        m_window->findChild<QAction *>(QStringLiteral("refresh"))->trigger();
        QTRY_VERIFY(names().contains(QStringLiteral("late.txt")));
        QFile::remove(home("folder/late.txt"));
    }

    void refreshKeepsPassword()
    {
        int asked = 0;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        m_window->openArchive(home("hidden.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("hidden.7z")));
        auto *refresh = m_window->findChild<QAction *>(QStringLiteral("refresh"));
        refresh->trigger();
        refresh->trigger(); // Twice, the first still reading.
        QTRY_VERIFY(!m_window->isReading());
        QCOMPARE(m_window->location(), archiveLocation(home("hidden.7z")));
        QCOMPARE(asked, 1);
    }

    void refreshOfDeletedArchiveLeavesIt()
    {
        QVERIFY(QFile::copy(home("plain.7z"), home("vanishing.7z")));
        m_window->openArchive(home("vanishing.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("vanishing.7z")));
        QVERIFY(QFile::remove(home("vanishing.7z")));
        whenShown<QMessageBox>([](QMessageBox *box) { box->accept(); });
        m_window->findChild<QAction *>(QStringLiteral("refresh"))->trigger();
        QTRY_COMPARE(m_window->location(), diskLocation(m_home));
        QVERIFY(!names().contains(QStringLiteral("b.txt")));
    }

    void refreshAfterFolderRemovedFromArchive()
    {
        QVERIFY(QFile::copy(home("plain.7z"), home("shrinking.7z")));
        m_window->openArchive(home("shrinking.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("shrinking.7z")));
        m_window->navigate(archiveLocation(home("shrinking.7z"), QStringLiteral("dir")));
        sevenZip({QStringLiteral("d"), home("shrinking.7z"), QStringLiteral("dir")});
        m_window->findChild<QAction *>(QStringLiteral("refresh"))->trigger();
        // The nearest folder that is still there.
        QTRY_COMPARE(m_window->location(), archiveLocation(home("shrinking.7z")));
        QTRY_COMPARE(names(), QStringList{"b.txt"});
        QFile::remove(home("shrinking.7z"));
    }

    void backKeepsArchiveThatFailedToOpen()
    {
        // A failure that is not about the place (here a damaged file, as
        // while it is still being written) does not drop it from Back.
        QVERIFY(QFile::copy(home("plain.7z"), home("flaky.7z")));
        m_window->openArchive(home("flaky.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("flaky.7z")));
        m_window->goUp();
        QVERIFY(QFile::rename(home("flaky.7z"), home("flaky.good")));
        writeFile(home("flaky.7z"), "not yet\n");
        whenShown<QMessageBox>([](QMessageBox *box) { box->accept(); });
        m_window->goBack();
        QTRY_VERIFY(!m_window->isReading());
        QCOMPARE(m_window->location(), diskLocation(m_home));
        QVERIFY(QFile::remove(home("flaky.7z")));
        QVERIFY(QFile::rename(home("flaky.good"), home("flaky.7z")));
        m_window->goBack();
        QTRY_COMPARE(m_window->location(), archiveLocation(home("flaky.7z")));
        QFile::remove(home("flaky.7z"));
    }

    void sidePanelHasFolderTree()
    {
        auto *selector = m_window->findChild<QComboBox *>(QStringLiteral("sidePanelSelector"));
        QVERIFY(selector);
        QCOMPARE(selector->count(), 3);
        QCOMPARE(selector->itemText(0), QStringLiteral("Bookmarks"));
        QCOMPARE(selector->itemText(1), QStringLiteral("Filesystem"));
        QCOMPARE(selector->itemText(2), QStringLiteral("History"));
        QCOMPARE(selector->currentIndex(), 1);
        QVERIFY(tree());
        QVERIFY(tree()->isVisible());
        selector->setCurrentIndex(0);
        QVERIFY(bookmarkList()->isVisible());
        QVERIFY(!tree()->isVisible());
        selector->setCurrentIndex(2);
        QVERIFY(historyList()->isVisible());
        QVERIFY(!bookmarkList()->isVisible());
    }

    void addingBookmarkKeepsOnePerPlace()
    {
        m_window->navigate(diskLocation(home("folder")));
        trigger("addBookmark");
        trigger("addBookmark");
        QCOMPARE(m_settings->bookmarks().size(), 1);
        QCOMPARE(m_settings->bookmarks().first().location, diskLocation(home("folder")));
        QVERIFY(m_settings->bookmarks().first().created.isValid());
        QCOMPARE(bookmarkList()->topLevelItemCount(), 1);
        QCOMPARE(bookmarkList()->topLevelItem(0)->text(0), QStringLiteral("folder"));
        QCOMPARE(tipText(bookmarkList()->topLevelItem(0)->toolTip(0)), home("folder"));
    }

    void bookmarkOpensInItsView()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        m_window->navigate(archiveLocation(home("plain.7z"), QStringLiteral("dir")));
        flatAction()->setChecked(true);
        trigger("addBookmark");
        flatAction()->setChecked(false);
        m_window->navigate(diskLocation(m_home));

        activate(bookmarkList(), bookmarkList()->topLevelItem(0));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), QStringLiteral("dir")));
        QVERIFY(flatAction()->isChecked());
        QCOMPARE(m_settings->bookmarks().first().uses, 1);
        QVERIFY(m_settings->bookmarks().first().lastUsed.isValid());
    }

    void ctrlDBookmarks()
    {
        // Before the Bookmarks menu was ever opened. Shortcuts need an
        // active window.
        m_window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        // The list has the keys at start (in the address bar, Ctrl+D
        // deletes a character, as in any line edit).
        QCOMPARE(QApplication::focusWidget(), m_view);
        QTest::keyClick(m_view, Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(m_settings->bookmarks().size(), 1);
    }

    void bookmarkViewLastsOneVisit()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        m_window->navigate(archiveLocation(home("plain.7z"), QStringLiteral("dir")));
        flatAction()->setChecked(false);
        trigger("addBookmark");
        flatAction()->setChecked(true);
        m_window->navigate(diskLocation(m_home));

        activate(bookmarkList(), bookmarkList()->topLevelItem(0));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), QStringLiteral("dir")));
        QVERIFY(!flatAction()->isChecked());
        QCOMPARE(names(), (QStringList{"a.txt", "c d.txt"}));
        // The saved default stays flat.
        QCOMPARE(m_settings->archiveView(), core::ArchiveView::Flat);
    }

    void doubleClickOpensBookmarkOnce()
    {
        m_window->navigate(diskLocation(home("folder")));
        trigger("addBookmark");
        m_window->navigate(diskLocation(m_home));
        m_window->findChild<QComboBox *>(QStringLiteral("sidePanelSelector"))->setCurrentIndex(0);
        const QRect rect = bookmarkList()->visualItemRect(bookmarkList()->topLevelItem(0));
        doubleClick(bookmarkList()->viewport(), rect.center());
        QTRY_COMPARE(m_window->location(), diskLocation(home("folder")));
        QCOMPARE(m_settings->bookmarks().first().uses, 1);
    }

    void doubleClickOpensTheHistoryEntryClicked()
    {
        m_window->navigate(diskLocation(home("folder/inner")));
        m_window->navigate(diskLocation(home("folder")));
        m_window->navigate(diskLocation(m_home));
        m_window->findChild<QComboBox *>(QStringLiteral("sidePanelSelector"))->setCurrentIndex(2);
        QTreeWidgetItem *inner = historyList()->topLevelItem(1)->child(2);
        QCOMPARE(tipText(inner->toolTip(0)), home("folder/inner"));
        const QRect rect = historyList()->visualItemRect(inner);
        doubleClick(historyList()->viewport(), rect.center());
        QTRY_COMPARE(m_window->location(), diskLocation(home("folder/inner")));
        QTest::qWait(50);
        QCOMPARE(m_window->location(), diskLocation(home("folder/inner")));
    }

    void removingBookmark()
    {
        trigger("addBookmark");
        m_window->navigate(diskLocation(home("folder")));
        trigger("addBookmark");
        QCOMPARE(bookmarkList()->topLevelItemCount(), 2);
        bookmarkList()->setCurrentItem(bookmarkList()->topLevelItem(0));
        trigger("removeBookmark");
        QCOMPARE(m_settings->bookmarks().size(), 1);
        QCOMPARE(m_settings->bookmarks().first().location, diskLocation(home("folder")));
        QCOMPARE(bookmarkList()->topLevelItemCount(), 1);
    }

    void bookmarksMenuOpensThem()
    {
        m_window->navigate(diskLocation(home("folder")));
        trigger("addBookmark");
        m_window->navigate(diskLocation(m_home));
        auto *menu = m_window->findChild<QMenu *>(QStringLiteral("bookmarksMenu"));
        QVERIFY(menu);
        emit menu->aboutToShow();
        QAction *open = nullptr;
        for (QAction *action : menu->actions()) {
            if (action->text() == QStringLiteral("folder"))
                open = action;
        }
        QVERIFY(open);
        open->trigger();
        QCOMPARE(m_window->location(), diskLocation(home("folder")));
    }

    void historyRecordsArchivesAndFolders()
    {
        m_window->navigate(diskLocation(home("folder")));
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        // A folder inside an archive is not a recent folder.
        m_window->navigate(archiveLocation(home("plain.7z"), QStringLiteral("dir")));
        QCOMPARE(m_settings->recentArchives(), QStringList{home("plain.7z")});
        QCOMPARE(m_settings->recentFolders().first(), home("folder"));
        QVERIFY(!m_settings->recentFolders().contains(QStringLiteral("dir")));

        QCOMPARE(historyList()->topLevelItemCount(), 2);
        QTreeWidgetItem *archives = historyList()->topLevelItem(0);
        QCOMPARE(archives->text(0), QStringLiteral("Recent archives"));
        QCOMPARE(archives->childCount(), 1);
        QCOMPARE(archives->child(0)->text(0), QStringLiteral("plain.7z"));
        QCOMPARE(tipText(archives->child(0)->toolTip(0)), home("plain.7z"));
        QCOMPARE(historyList()->topLevelItem(1)->text(0), QStringLiteral("Recent folders"));
        QCOMPARE(historyList()->topLevelItem(1)->child(0)->text(0), QStringLiteral("folder"));
    }

    void historyOpensPlaces()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        m_window->navigate(diskLocation(home("folder")));
        m_window->navigate(diskLocation(m_home));
        activate(historyList(), historyList()->topLevelItem(0)->child(0));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QTreeWidgetItem *folders = historyList()->topLevelItem(1);
        QTreeWidgetItem *folder = nullptr;
        for (int i = 0; i < folders->childCount(); ++i) {
            if (tipText(folders->child(i)->toolTip(0)) == home("folder"))
                folder = folders->child(i);
        }
        QVERIFY(folder);
        activate(historyList(), folder);
        QCOMPARE(m_window->location(), diskLocation(home("folder")));
    }

    void clearingHistory()
    {
        m_window->navigate(diskLocation(home("folder")));
        trigger("clearHistory");
        QVERIFY(m_settings->recentArchives().isEmpty());
        QVERIFY(m_settings->recentFolders().isEmpty());
        QCOMPARE(historyList()->topLevelItem(0)->childCount(), 0);
        QCOMPARE(historyList()->topLevelItem(1)->childCount(), 0);
    }

    void noBookmarkUsesWithoutHistory()
    {
        // As PeaZip: use counts and dates are history data.
        m_window->findChild<QAction *>(QStringLiteral("saveHistory"))->setChecked(false);
        m_window->navigate(diskLocation(home("folder")));
        trigger("addBookmark");
        activate(bookmarkList(), bookmarkList()->topLevelItem(0));
        QCOMPARE(m_settings->bookmarks().first().uses, 0);
        QVERIFY(!m_settings->bookmarks().first().lastUsed.isValid());
    }

    void historyHidesPlacesThatAreGone()
    {
        QVERIFY(QDir().mkpath(home("passing")));
        m_window->navigate(diskLocation(home("passing")));
        m_window->navigate(diskLocation(m_home));
        QVERIFY(QDir().rmdir(home("passing")));
        m_window->navigate(diskLocation(home("folder")));
        QTreeWidgetItem *folders = historyList()->topLevelItem(1);
        for (int i = 0; i < folders->childCount(); ++i)
            QVERIFY(tipText(folders->child(i)->toolTip(0)) != home("passing"));
    }

    void bookmarkMenuOnlyOverBookmarks()
    {
        trigger("addBookmark");
        m_window->findChild<QComboBox *>(QStringLiteral("sidePanelSelector"))->setCurrentIndex(0);
        bool shown = false;
        bool offersRemove = false;
        whenShown<QMenu>([&](QMenu *menu) {
            shown = true;
            for (QAction *action : menu->actions())
                offersRemove |= action->objectName() == QStringLiteral("removeBookmark");
            menu->close();
        });
        const QRect item = bookmarkList()->visualItemRect(bookmarkList()->topLevelItem(0));
        emit bookmarkList()->customContextMenuRequested(item.bottomLeft() + QPoint(5, 40));
        QTest::qWait(100);
        QVERIFY(!shown);
        emit bookmarkList()->customContextMenuRequested(item.center());
        QTRY_VERIFY(shown);
        QVERIFY(offersRemove);
    }

    void historyCanBeSwitchedOff()
    {
        auto *save = m_window->findChild<QAction *>(QStringLiteral("saveHistory"));
        QVERIFY(save);
        QVERIFY(save->isChecked());
        save->setChecked(false);
        QVERIFY(!m_settings->saveHistory());
        m_window->navigate(diskLocation(home("folder")));
        QVERIFY(m_settings->recentFolders().isEmpty());
    }

    void treeFollowsLocation()
    {
        m_window->navigate(diskLocation(home("folder/inner")));
        QTRY_COMPARE(treeModel()->filePath(tree()->currentIndex()), home("folder/inner"));
        // Inside an archive, the tree shows the archive's folder.
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        QTRY_COMPARE(treeModel()->filePath(tree()->currentIndex()), m_home);
    }

    void clickingTreeNavigates()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        const QModelIndex folder = treeModel()->index(home("folder"));
        QVERIFY(folder.isValid());
        emit tree()->clicked(folder);
        QTRY_COMPARE(m_window->location(), diskLocation(home("folder")));
    }

    void flatToggleKeepsLocation()
    {
        QVERIFY(!action("flatView")->isEnabled());
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        activate(QStringLiteral("dir"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), "dir"));
        QVERIFY(action("flatView")->isEnabled());
        QVERIFY(!action("flatView")->isChecked());

        action("flatView")->trigger();
        QCOMPARE(sortedNames(), (QStringList{"b.txt", "dir", "dir/a.txt", "dir/c d.txt"}));
        QCOMPARE(m_window->location(), archiveLocation(home("plain.7z"), "dir"));
        QCOMPARE(core::Settings(m_settings->fileName()).archiveView(), core::ArchiveView::Flat);
        // Not a history step: back goes to where we were before "dir".
        m_window->goBack();
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        m_window->goForward();
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), "dir"));

        action("flatView")->trigger();
        QCOMPARE(sortedNames(), (QStringList{"a.txt", "c d.txt"}));
        QCOMPARE(m_settings->archiveView(), core::ArchiveView::Browse);
    }

    void activatingFolderInFlatViewBrowsesIt()
    {
        m_window->openArchive(home("plain.7z"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z")));
        action("flatView")->trigger();
        QVERIFY(action("flatView")->isChecked());
        QCOMPARE(names().size(), 4);
        activate(QStringLiteral("dir"));
        QTRY_COMPARE(m_window->location(), archiveLocation(home("plain.7z"), "dir"));
        QCOMPARE(sortedNames(), (QStringList{"a.txt", "c d.txt"}));
        QVERIFY(!action("flatView")->isChecked());
        // Review finding: that saved browsing as the default, so every
        // archive opened in it from then on.
        QCOMPARE(m_settings->archiveView(), core::ArchiveView::Flat);
    }

    void browsePackagesOption()
    {
        QVERIFY(action("browsePackages")->isChecked());
        action("browsePackages")->trigger();
        QVERIFY(!action("browsePackages")->isChecked());
        QVERIFY(!core::Settings(m_settings->fileName()).browsePackages());
        // A disc image is now opened with the desktop's application.
        activate(QStringLiteral("disc.iso"));
        QCOMPARE(m_desktop.urls, QList<QUrl>{QUrl::fromLocalFile(home("disc.iso"))});
        QVERIFY(!m_window->isReading());
    }

private:
    QTreeWidget *bookmarkList() const
    {
        return m_window->findChild<QTreeWidget *>(QStringLiteral("bookmarkList"));
    }

    QTreeWidget *historyList() const
    {
        return m_window->findChild<QTreeWidget *>(QStringLiteral("historyList"));
    }

    QAction *flatAction() const
    {
        return m_window->findChild<QAction *>(QStringLiteral("flatView"));
    }

    void trigger(const char *name) const
    {
        auto *action = m_window->findChild<QAction *>(QLatin1String(name));
        QVERIFY2(action, name);
        action->trigger();
    }

    // The events a real double-click sends; QTest::mouseDClick() sends
    // only the third, which item views ignore without the press before it.
    static void doubleClick(QWidget *widget, QPoint pos)
    {
        QTest::mousePress(widget, Qt::LeftButton, {}, pos);
        QTest::mouseRelease(widget, Qt::LeftButton, {}, pos);
        QTest::mouseDClick(widget, Qt::LeftButton, {}, pos);
        QTest::mouseRelease(widget, Qt::LeftButton, {}, pos);
    }

    // As a click or Enter in the list does.
    static void activate(QTreeWidget *list, QTreeWidgetItem *item)
    {
        QVERIFY(list && item);
        list->setCurrentItem(item);
        emit list->itemActivated(item, 0);
    }

    QTreeView *tree() const
    {
        auto *found = m_window->findChild<QTreeView *>(QStringLiteral("folderTree"));
        if (!found)
            qFatal("no folder tree");
        return found;
    }

    QFileSystemModel *treeModel() const
    {
        return qobject_cast<QFileSystemModel *>(tree()->model());
    }

    QString home(const QString &relative) const { return m_home + QLatin1Char('/') + relative; }

    // Names in the list, in the order shown.
    QStringList names() const
    {
        QStringList result;
        const QAbstractItemModel *model = m_view->model();
        const QModelIndex root = m_view->rootIndex();
        for (int row = 0; row < model->rowCount(root); ++row)
            result << model->index(row, 0, root).data().toString();
        return result;
    }

    QStringList sortedNames() const
    {
        QStringList result = names();
        result.sort();
        return result;
    }

    QStringList selectedNames() const
    {
        QStringList result;
        const QModelIndexList rows = m_view->selectionModel()->selectedRows();
        for (const QModelIndex &row : rows)
            result << row.data().toString();
        return result;
    }

    QModelIndex rowNamed(const QString &name) const
    {
        const QAbstractItemModel *model = m_view->model();
        const QModelIndex root = m_view->rootIndex();
        for (int row = 0; row < model->rowCount(root); ++row) {
            const QModelIndex index = model->index(row, 0, root);
            if (index.data().toString() == name)
                return index;
        }
        return QModelIndex();
    }

    // Double-click or Enter on the row named name.
    static app::TaskDialog *visibleTaskDialog()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *dialog = qobject_cast<app::TaskDialog *>(widget);
            if (dialog && dialog->isVisible())
                return dialog;
        }
        return nullptr;
    }

    // The task window once its task is over: Close is enabled then. Until
    // then, closing it stops the task instead.
    static bool taskFinished()
    {
        app::TaskDialog *dialog = visibleTaskDialog();
        auto *buttons = dialog ? dialog->findChild<QDialogButtonBox *>() : nullptr;
        return buttons && buttons->button(QDialogButtonBox::Close)->isEnabled();
    }

    static QString taskDialogText()
    {
        QStringList texts;
        if (app::TaskDialog *dialog = visibleTaskDialog()) {
            for (const QLabel *label : dialog->findChildren<QLabel *>())
                texts << label->text();
            for (const QPlainTextEdit *log : dialog->findChildren<QPlainTextEdit *>())
                texts << log->toPlainText();
        }
        return texts.join(QLatin1Char('\n'));
    }

    struct DropResult
    {
        bool entered = false;
        bool dropped = false;
        Qt::DropAction action = Qt::IgnoreAction;
    };

    // Drops local files on the middle of target, a widget of the window,
    // delivered as Qt delivers a file manager's drop: to the widget there
    // that accepts drops, or its nearest parent that does.
    DropResult dropOn(const QStringList &paths, QWidget *target,
                      Qt::DropActions actions = Qt::CopyAction,
                      Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        QMimeData data;
        QList<QUrl> urls;
        for (const QString &path : paths)
            urls << QUrl::fromLocalFile(path);
        data.setUrls(urls);
        // File managers offer the paths as text too.
        QStringList texts;
        for (const QUrl &url : urls)
            texts << url.toString();
        data.setText(texts.join(QLatin1Char('\n')));
        const QPoint inWindow = target->mapTo(m_window.get(), target->rect().center());
        QWidget *receiver = m_window->childAt(inWindow);
        while (receiver && !receiver->acceptDrops())
            receiver = receiver->parentWidget();
        DropResult result;
        if (!receiver)
            return result;
        const QPoint at = receiver->mapFrom(m_window.get(), inWindow);
        // Qt 6.4 has only the QPoint constructor, deprecated later.
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        QDragEnterEvent enter(at, actions, &data, Qt::LeftButton, modifiers);
        QT_WARNING_POP
        QApplication::sendEvent(receiver, &enter);
        result.entered = enter.isAccepted();
        if (!result.entered)
            return result;
        QDropEvent dropped(QPointF(at), actions, &data, Qt::LeftButton, modifiers);
        QApplication::sendEvent(receiver, &dropped);
        result.dropped = dropped.isAccepted();
        result.action = dropped.dropAction();
        return result;
    }

    bool drop(const QStringList &paths, QWidget *target)
    {
        return dropOn(paths, target).dropped;
    }

    void activate(const QString &name)
    {
        QTRY_VERIFY2(rowNamed(name).isValid(), qPrintable(names().join(QLatin1Char(','))));
        emit m_view->activated(rowNamed(name));
    }

    static QString peaFixture(const char *name)
    {
        return QStringLiteral(CEAZIP_TEST_DATA_DIR "/pea/") + QLatin1String(name);
    }

    QAction *action(const char *name) const
    {
        auto *found = m_window->findChild<QAction *>(QLatin1String(name));
        if (!found)
            qFatal("no action %s", name);
        return found;
    }

    template <typename T>
    void whenShown(std::function<void(T *)> handler)
    {
        testsupport::whenShown<T>(m_watchers.get(), std::move(handler));
    }

    void sevenZip(const QStringList &arguments)
    {
        QProcess process;
        process.start(m_sevenZip, arguments);
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
    }

    QString m_sevenZip;
    QTemporaryDir m_tmp;
    QString m_home;
    UrlRecorder m_desktop;
    std::unique_ptr<QObject> m_watchers;
    std::unique_ptr<QTemporaryDir> m_settingsDir;
    std::unique_ptr<core::Settings> m_settings;
    std::unique_ptr<app::MainWindow> m_window;
    QTreeView *m_view = nullptr;
    QLineEdit *m_address = nullptr;
};

QTEST_MAIN(TestBrowser)
#include "tst_browser.moc"
