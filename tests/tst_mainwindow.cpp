// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/MainWindow, run against the 7-Zip found on the
// system (skipped when there is none)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "AceWriter.h"
#include "app/ArchiveModel.h"
#include "app/FiltersDialog.h"
#include "app/MainWindow.h"
#include "app/PasswordDialog.h"
#include "app/PasswordManagerDialog.h"
#include "pea/PasswordList.h"
#include "app/TaskDialog.h"

#include "core/Location.h"
#include "core/Settings.h"
#include "core/backends/SevenZipLocator.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QItemSelectionModel>
#include <QLabel>
#include <QCheckBox>
#include <QToolButton>
#include <QTableWidget>
#include <QMenu>
#include <QAbstractButton>
#include <QLineEdit>
#include <QMessageBox>
#include <QItemSelectionModel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QDateTime>
#include <QTest>
#include "core/ArchiveTree.h"
#include <unistd.h>
#include <fcntl.h>
#include <QDirIterator>

#include <sys/stat.h>
#include <QTimer>
#include <QUrl>
#include <QTreeView>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QProgressDialog>
#include <QStatusBar>

#include <atomic>
#include <chrono>
#include <functional>
#include <thread>

#include "WindowTestSupport.h"

using namespace ceazip;

namespace {

using testsupport::readFile;
using testsupport::writeFile;

app::TaskDialog *visibleTaskDialog()
{
    const QWidgetList widgets = QApplication::topLevelWidgets();
    for (QWidget *widget : widgets) {
        auto *dialog = qobject_cast<app::TaskDialog *>(widget);
        if (dialog && dialog->isVisible())
            return dialog;
    }
    return nullptr;
}

// True once the visible task dialog's task has ended.
bool taskDialogFinished()
{
    app::TaskDialog *dialog = visibleTaskDialog();
    if (!dialog)
        return false;
    auto *buttons = dialog->findChild<QDialogButtonBox *>();
    return buttons && buttons->button(QDialogButtonBox::Close)->isEnabled();
}

QString taskDialogText()
{
    QStringList texts;
    if (app::TaskDialog *dialog = visibleTaskDialog()) {
        const QList<QLabel *> labels = dialog->findChildren<QLabel *>();
        for (const QLabel *label : labels)
            texts << label->text();
        // And the log.
        const QList<QPlainTextEdit *> logs = dialog->findChildren<QPlainTextEdit *>();
        for (const QPlainTextEdit *log : logs)
            texts << log->toPlainText();
    }
    return texts.join(QLatin1Char('\n'));
}

void closeTaskDialog()
{
    if (app::TaskDialog *dialog = visibleTaskDialog())
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Close)->click();
}

// Stands in for the desktop: records what QDesktopServices would open.
class UrlRecorder : public QObject
{
    Q_OBJECT

public:
    QList<QUrl> urls;

public slots:
    void open(const QUrl &url) { urls << url; }
};

} // namespace

class TestMainWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        m_sevenZip = core::findSevenZip(QString());
        if (m_sevenZip.isEmpty()) {
            // CI sets this, so a missing 7-Zip fails instead of skipping.
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("7-Zip is not installed, and CEAZIP_REQUIRE_7Z is set");
            QSKIP("7-Zip is not installed");
        }
        QVERIFY(m_tmp.isValid());
        // The window starts in the home folder: an empty one.
        QVERIFY(QDir().mkpath(m_tmp.filePath(QStringLiteral("home"))));
        qputenv("HOME", QFile::encodeName(m_tmp.filePath(QStringLiteral("home"))));

        const QString src = m_tmp.filePath(QStringLiteral("src"));
        writeFile(src + QStringLiteral("/dir/a.txt"), "hello\n");
        writeFile(src + QStringLiteral("/b.txt"), "world\n");
        writeFile(src + QStringLiteral("/dir/c d.txt"), "spaces\n");

        sevenZip({QStringLiteral("a"), m_tmp.filePath(QStringLiteral("plain.7z")), src + "/dir",
                  src + "/b.txt"});
        sevenZip({QStringLiteral("a"), QStringLiteral("-ppw"), QStringLiteral("-mhe=on"),
                  m_tmp.filePath(QStringLiteral("hidden.7z")), src + "/dir", src + "/b.txt"});
        sevenZip({QStringLiteral("a"), QStringLiteral("-tzip"), QStringLiteral("-ppw"),
                  m_tmp.filePath(QStringLiteral("locked.zip")), src + "/dir", src + "/b.txt"});
        writeFile(m_tmp.filePath(QStringLiteral("not-an-archive.7z")), "just text\n");
    }

    void init()
    {
        m_watchers = std::make_unique<QObject>();
        m_settingsDir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_settingsDir->isValid());
        m_settings = std::make_unique<core::Settings>(
            m_settingsDir->filePath(QStringLiteral("CeaZip.conf")));
        // These tests are about opening, testing and extracting; they look
        // at every item, as the flat view shows them.
        m_settings->setArchiveView(core::ArchiveView::Flat);
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        QVERIFY(m_view);
    }

    void cleanup()
    {
        // Nothing the test left open may answer the next test's dialogs.
        testsupport::closeOtherWindows(m_window.get());
        m_window.reset();
        m_settings.reset();
        m_settingsDir.reset();
        // Handlers still waiting for a dialog refer to the finished test's
        // locals; they must not run during the next test.
        m_watchers.reset();
        app::MainWindow::lookAlikesHookForTests = nullptr;
    }

    void startsInHomeFolder()
    {
        QCOMPARE(m_window->location(), core::diskLocation(QDir::homePath()));
        QVERIFY(m_window->archivePath().isEmpty());
    }

    void opensAndListsArchive()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        // dir, dir/a.txt, "dir/c d.txt", b.txt
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        QCOMPARE(m_window->archivePath(), m_tmp.filePath(QStringLiteral("plain.7z")));
        QVERIFY(m_window->windowTitle().contains(QStringLiteral("plain.7z")));
        QVERIFY(m_view->isSortingEnabled());
    }

    void reportsFileThatIsNotAnArchive()
    {
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        });
        m_window->openArchive(m_tmp.filePath(QStringLiteral("not-an-archive.7z")));
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY2(shown.contains(QStringLiteral("Cannot open the file as")),
                 qPrintable(shown));
        QCOMPARE(m_window->location(), core::diskLocation(QDir::homePath()));
        QVERIFY(m_window->archivePath().isEmpty());
    }

    // Tools > Password manager keeps its list beside the settings (in
    // PeaZip's format); once opened, the password prompt offers it.
    void passwordManagerFillsThePrompt()
    {
        whenShown<app::PasswordManagerDialog>([](app::PasswordManagerDialog *dialog) {
            dialog->findChild<QLineEdit *>(QStringLiteral("masterPassword"))->setText(QStringLiteral("master"));
            dialog->findChild<QLineEdit *>(QStringLiteral("confirmMaster"))->setText(QStringLiteral("master"));
            dialog->findChild<QAbstractButton *>(QStringLiteral("unlock"))->click();
            dialog->findChild<QAbstractButton *>(QStringLiteral("add"))->click();
            auto *table = dialog->findChild<QTableWidget *>(QStringLiteral("entries"));
            qobject_cast<QLineEdit *>(table->cellWidget(0, 0))->setText(QStringLiteral("pw"));
            table->item(0, 1)->setText(QStringLiteral("test archives"));
            dialog->accept();
        });
        QAction *manager = m_window->findChild<QAction *>(QStringLiteral("passwordManager"));
        QVERIFY(manager);
        manager->trigger();
        const QString list = m_settingsDir->filePath(QStringLiteral("pm"));
        QTRY_VERIFY(QFile::exists(list));
        QCOMPARE(pea::readPasswordList(list, QStringLiteral("master")).entries.size(), 1);

        bool offered = false;
        whenShown<app::PasswordDialog>([&offered](app::PasswordDialog *dialog) {
            auto *saved = dialog->findChild<QToolButton *>(QStringLiteral("savedPasswords"));
            offered = saved->isEnabled();
            const QList<QAction *> actions = saved->menu()->actions();
            if (!actions.isEmpty() && actions.first()->text() == QStringLiteral("test archives"))
                actions.first()->trigger();
            dialog->accept();
        });
        m_window->openArchive(m_tmp.filePath(QStringLiteral("hidden.7z")));
        QTRY_COMPARE(m_window->location(), core::archiveLocation(m_tmp.filePath(QStringLiteral("hidden.7z"))));
        QVERIFY(offered);
    }

    void asksPasswordForEncryptedHeaders()
    {
        bool asked = false;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            asked = true;
            QCOMPARE(dialog->findChild<QLineEdit *>(QStringLiteral("password"))->echoMode(), QLineEdit::Password);
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        m_window->openArchive(m_tmp.filePath(QStringLiteral("hidden.7z")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        QVERIFY(asked);
    }

    void wrongPasswordAsksAgainUntilCancelled()
    {
        int asked = 0;
        std::function<void(app::PasswordDialog *)> answer;
        answer = [this, &asked, &answer](app::PasswordDialog *dialog) {
            ++asked;
            if (asked == 1) {
                dialog->setSecret(core::Secret{QStringLiteral("wrong"), {}, {}});
                dialog->accept();
                whenShown<app::PasswordDialog>(answer);
            } else {
                dialog->reject();
            }
        };
        whenShown<app::PasswordDialog>(answer);
        m_window->openArchive(m_tmp.filePath(QStringLiteral("hidden.7z")));
        QTRY_COMPARE(asked, 2);
        QTest::qWait(200);
        QCOMPARE(asked, 2);
        QCOMPARE(m_window->location(), core::diskLocation(QDir::homePath()));
        QVERIFY(m_window->archivePath().isEmpty());
    }

    void testsArchive()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        m_window->testArchive();
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
    }

    void aceArchives()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("unace"));
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("unace is not installed");
            QSKIP("unace is not installed");
        }
        using testsupport::AceItem;
        using testsupport::AceWriter;
        const QString dir = m_tmp.filePath(QStringLiteral("ace"));
        const QByteArray longName = "docs\\" + QByteArray(120, 'L') + ".txt";
        const QString archive = dir + QStringLiteral("/docs.ace");
        writeFile(archive, AceWriter::archive({{"docs", {}, true},
                                               {"docs\\a.txt", "a\n"},
                                               {longName, "long\n"}}));

        // Read by CeaZip itself: unace's list breaks on long names.
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(archive));
        QCOMPARE(m_view->model()->rowCount(), 3);

        m_window->testArchive();
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();

        const QString out = dir + QStringLiteral("/out");
        QVERIFY(QDir().mkpath(out));
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
        QTRY_COMPARE(readFile(out + QStringLiteral("/docs/docs/a.txt")), QByteArray("a\n"));
        QCOMPARE(readFile(out + QStringLiteral("/docs/docs/") + QString(120, QLatin1Char('L'))
                          + QStringLiteral(".txt")),
                 QByteArray("long\n"));
        QCOMPARE(QDir(out).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList{QStringLiteral("docs")});

        // Again: kept (Skip), then renamed; unace alone would stop at a
        // question nobody can answer.
        writeFile(out + QStringLiteral("/docs/docs/a.txt"), "mine\n");
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QTRY_COMPARE(QDir(out).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                     QStringList{QStringLiteral("docs")});
        QCOMPARE(readFile(out + QStringLiteral("/docs/docs/a.txt")), QByteArray("mine\n"));
        m_settings->setOverwritePolicy(core::OverwritePolicy::RenameExtracted);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QTRY_COMPARE(readFile(out + QStringLiteral("/docs/docs/a_1.txt")), QByteArray("a\n"));
        m_settings->setOverwritePolicy(core::OverwritePolicy::Skip);

        QString shown;
        auto answer = [&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        };
        // Selected items: ACE archives are extracted whole, as in PeaZip.
        m_view->selectionModel()->select(m_view->model()->index(0, 0),
                                         QItemSelectionModel::Select | QItemSelectionModel::Rows);
        whenShown<QMessageBox>(answer);
        m_window->extractArchive(out, true);
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY(!visibleTaskDialog());

        // Names unace would write outside the folder: refused.
        const QString target = dir + QStringLiteral("/absolute.txt");
        QByteArray absolute = QFile::encodeName(target);
        absolute.replace('/', '\\');
        const QString unsafe = dir + QStringLiteral("/unsafe.ace");
        writeFile(unsafe, AceWriter::archive({{absolute, "abs\n"}, {"..\\up.txt", "up\n"}}));
        m_window->openArchive(unsafe);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(unsafe));
        shown.clear();
        whenShown<QMessageBox>(answer);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY2(shown.contains(QStringLiteral("../up.txt")), qPrintable(shown));
        QVERIFY(!visibleTaskDialog());
        QVERIFY(!QFile::exists(target));
        QVERIFY(!QFile::exists(out + QStringLiteral("/up.txt")));

        // Encrypted: unace would ask for the password on standard input.
        AceItem secret{"secret.txt", "s\n"};
        secret.flags |= 0x4000;
        const QString locked = dir + QStringLiteral("/locked.ace");
        writeFile(locked, AceWriter::archive({secret}));
        m_window->openArchive(locked);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(locked));
        shown.clear();
        whenShown<QMessageBox>(answer);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY(!visibleTaskDialog());

        // A damaged file fails its test.
        QByteArray damaged = AceWriter::archive({{"bad.txt", "hello\n"}});
        damaged[damaged.size() - 2] = char(damaged.at(damaged.size() - 2) ^ 1);
        const QString broken = dir + QStringLiteral("/broken.ace");
        writeFile(broken, damaged);
        m_window->openArchive(broken);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(broken));
        m_window->testArchive();
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("unace failed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
    }

    void zpaqArchives()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("zpaq"));
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("zpaq is not installed");
            QSKIP("zpaq is not installed");
        }
        const QString dir = m_tmp.filePath(QStringLiteral("zpaq"));
        writeFile(dir + QStringLiteral("/src/a.txt"), "a\n");
        writeFile(dir + QStringLiteral("/src/sub/b.txt"), "b\n");
        auto zpaq = [&program](const QStringList &args, const QString &in = QString()) {
            QProcess process;
            process.setWorkingDirectory(in);
            process.start(program, args);
            QVERIFY(process.waitForFinished(30000));
            QCOMPARE(process.exitCode(), 0);
        };
        const QString archive = dir + QStringLiteral("/rel.zpaq");
        zpaq({QStringLiteral("a"), archive, QStringLiteral("src")}, dir);

        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(archive));
        // Every item, as the flat view shows them.
        QCOMPARE(m_view->model()->rowCount(), 4);

        m_window->testArchive();
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();

        const QString out = dir + QStringLiteral("/out");
        QVERIFY(QDir().mkpath(out));
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
        QTRY_COMPARE(readFile(out + QStringLiteral("/rel/src/sub/b.txt")), QByteArray("b\n"));
        QCOMPARE(readFile(out + QStringLiteral("/rel/src/a.txt")), QByteArray("a\n"));
        // Nothing left of the work under way.
        QCOMPARE(QDir(out).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList{QStringLiteral("rel")});

        // Again: what is there is kept (Skip, the default), or the
        // extracted file renamed, as 7-Zip does.
        writeFile(out + QStringLiteral("/rel/src/a.txt"), "mine\n");
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QTRY_COMPARE(QDir(out).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                     QStringList{QStringLiteral("rel")});
        QCOMPARE(readFile(out + QStringLiteral("/rel/src/a.txt")), QByteArray("mine\n"));
        m_settings->setOverwritePolicy(core::OverwritePolicy::RenameExtracted);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QTRY_COMPARE(readFile(out + QStringLiteral("/rel/src/a_1.txt")), QByteArray("a\n"));
        QCOMPARE(readFile(out + QStringLiteral("/rel/src/a.txt")), QByteArray("mine\n"));
        m_settings->setOverwritePolicy(core::OverwritePolicy::Skip);

        // Selected items only.
        QAbstractItemModel *model = m_view->model();
        for (int row = 0; row < model->rowCount(); ++row) {
            const QModelIndex index = model->index(row, 0);
            if (index.data(app::ArchiveModel::PathRole).toString() == QStringLiteral("src/sub/"))
                m_view->selectionModel()->select(
                    index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        QCOMPARE(m_view->selectionModel()->selectedRows().size(), 1);
        const QString picked = dir + QStringLiteral("/picked");
        QVERIFY(QDir().mkpath(picked));
        m_window->extractArchive(picked, true);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QTRY_COMPARE(readFile(picked + QStringLiteral("/rel/src/sub/b.txt")), QByteArray("b\n"));
        QVERIFY(!QFile::exists(picked + QStringLiteral("/rel/src/a.txt")));

        // Stored at absolute paths: under the folder all the same.
        const QString absolute = dir + QStringLiteral("/abs.zpaq");
        zpaq({QStringLiteral("a"), absolute, dir + QStringLiteral("/src")});
        m_window->openArchive(absolute);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(absolute));
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QTRY_COMPARE(readFile(out + QStringLiteral("/abs") + dir + QStringLiteral("/src/a.txt")),
                     QByteArray("a\n"));

        // Names leading out of the folder: refused, nothing written.
        const QString inner = dir + QStringLiteral("/in");
        QVERIFY(QDir().mkpath(inner));
        const QString escaping = dir + QStringLiteral("/up.zpaq");
        zpaq({QStringLiteral("a"), escaping, QStringLiteral("../src/a.txt")}, inner);
        m_window->openArchive(escaping);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(escaping));
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        });
        const QString deep = dir + QStringLiteral("/deep/er");
        QVERIFY(QDir().mkpath(deep));
        m_window->extractArchive(deep, false);
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY2(shown.contains(QStringLiteral("../src/a.txt")), qPrintable(shown));
        QVERIFY(!visibleTaskDialog());
        QVERIFY(!QFile::exists(dir + QStringLiteral("/deep/src")));

        // A version added once listed, with names leading out: extracted
        // as listed, not as it is now.
        const QString grown = dir + QStringLiteral("/grown.zpaq");
        zpaq({QStringLiteral("a"), grown, QStringLiteral("src")}, dir);
        m_window->openArchive(grown);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(grown));
        writeFile(dir + QStringLiteral("/later.txt"), "later\n");
        zpaq({QStringLiteral("a"), grown, QStringLiteral("../later.txt")}, inner);
        const QString fresh = dir + QStringLiteral("/fresh/er");
        QVERIFY(QDir().mkpath(fresh));
        m_window->extractArchive(fresh, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QTRY_COMPARE(readFile(fresh + QStringLiteral("/grown/src/a.txt")), QByteArray("a\n"));
        QVERIFY(!QFile::exists(dir + QStringLiteral("/fresh/later.txt")));
        QVERIFY(!QFile::exists(fresh + QStringLiteral("/later.txt")));

        // Not a zpaq archive.
        const QString broken = dir + QStringLiteral("/broken.zpaq");
        writeFile(broken, "not an archive\n");
        shown.clear();
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        });
        m_window->openArchive(broken);
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY2(shown.contains(QStringLiteral("zpaq error")), qPrintable(shown));
    }

    // From an independent review: zpaq's warnings, archives replaced since
    // they were opened, and the modes zpaq gives what it extracts.
    void zpaqSafety()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("zpaq"));
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("zpaq is not installed");
            QSKIP("zpaq is not installed");
        }
        const QString dir = m_tmp.filePath(QStringLiteral("zpaqsafe"));
        auto zpaq = [&program](const QStringList &args, const QString &in, int expected = 0) {
            QProcess process;
            process.setWorkingDirectory(in);
            process.start(program, args);
            QVERIFY(process.waitForFinished(30000));
            QCOMPARE(process.exitCode(), expected);
        };
        writeFile(dir + QStringLiteral("/good.txt"), "good\n");
        writeFile(dir + QStringLiteral("/bad.txt"), "bad\n");

        // One name too long to write: zpaq extracts the rest and says 1,
        // which deleted it all. 1 is also its code for damaged data, so
        // what it wrote is kept where it is, and said, not moved over
        // files already there.
        const QString warned = dir + QStringLiteral("/warned.zpaq");
        zpaq({QStringLiteral("a"), warned, QStringLiteral("good.txt"), QStringLiteral("bad.txt"), QStringLiteral("-to"),
              QStringLiteral("good.txt"), QString(300, QLatin1Char('N')) + QStringLiteral(".txt")},
             dir);
        m_window->openArchive(warned);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(warned));
        const QString out = dir + QStringLiteral("/out");
        QVERIFY(QDir().mkpath(out));
        QString kept;
        whenShown<QMessageBox>([&kept](QMessageBox *box) {
            kept = box->text();
            box->accept();
        });
        m_window->extractArchive(out, false);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QTRY_VERIFY(!kept.isEmpty());
        QVERIFY2(kept.contains(QStringLiteral(".warned.part")), qPrintable(kept));
        QCOMPARE(readFile(out + QStringLiteral("/.warned.part/good.txt")), QByteArray("good\n"));
        QVERIFY(!QFile::exists(out + QStringLiteral("/warned")));

        // Replaced since it was opened by one with names leading out:
        // listed again, refused.
        const QString inner = dir + QStringLiteral("/in");
        QVERIFY(QDir().mkpath(inner));
        // The same size, the modification time put back: only the status
        // change time tells.
        writeFile(dir + QStringLiteral("/xx/bad.txt"), "bad\n");
        const QDateTime stamp = QDateTime::fromSecsSinceEpoch(1700000000);
        for (const QString &file : {dir + QStringLiteral("/xx/bad.txt"), dir + QStringLiteral("/bad.txt")}) {
            QFile f(file);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(stamp, QFileDevice::FileModificationTime));
        }
        const QString shared = dir + QStringLiteral("/shared.zpaq");
        zpaq({QStringLiteral("a"), shared, QStringLiteral("xx/bad.txt")}, dir);
        m_window->openArchive(shared);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(shared));
        const QString evil = inner + QStringLiteral("/evil.zpaq");
        zpaq({QStringLiteral("a"), evil, QStringLiteral("../bad.txt")}, inner);
        QCOMPARE(QFileInfo(evil).size(), QFileInfo(shared).size());
        const QDateTime modified = QFileInfo(shared).lastModified();
        QVERIFY(QFile::remove(shared));
        QVERIFY(QFile::copy(evil, shared));
        {
            QFile file(shared);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(modified, QFileDevice::FileModificationTime));
        }
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        });
        const QString deep = dir + QStringLiteral("/deep/er");
        QVERIFY(QDir().mkpath(deep));
        m_window->extractArchive(deep, false);
        QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(), 30000);
        QVERIFY2(shown.contains(QStringLiteral("../bad.txt")), qPrintable(shown));
        QTest::qWait(500);
        QVERIFY(!QFile::exists(dir + QStringLiteral("/deep/bad.txt")));

        // Stored as setuid and writable by all: extracted without either.
        const QString modes = dir + QStringLiteral("/modes");
        writeFile(modes + QStringLiteral("/open/run.sh"), "#!/bin/sh\n");
        QCOMPARE(::chmod(QFile::encodeName(modes + QStringLiteral("/open/run.sh")).constData(), 04777), 0);
        // Inside a folder its owner cannot read, as stored: still found.
        writeFile(modes + QStringLiteral("/open/shut/run2.sh"), "#!/bin/sh\n");
        QCOMPARE(::chmod(QFile::encodeName(modes + QStringLiteral("/open/shut/run2.sh")).constData(), 06755), 0);
        QCOMPARE(::chmod(QFile::encodeName(modes + QStringLiteral("/open/shut")).constData(), 0311), 0);
        QCOMPARE(::chmod(QFile::encodeName(modes + QStringLiteral("/open")).constData(), 0777), 0);
        const QString moded = dir + QStringLiteral("/moded.zpaq");
        zpaq({QStringLiteral("a"), moded, QStringLiteral("open"), QStringLiteral("open/shut/run2.sh")}, modes);
        QCOMPARE(::chmod(QFile::encodeName(modes + QStringLiteral("/open/shut")).constData(), 0755), 0);
        m_window->openArchive(moded);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(moded));
        m_window->extractArchive(out, false);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        const QByteArray script = QFile::encodeName(out + QStringLiteral("/moded/open/run.sh"));
        QTRY_VERIFY(QFile::exists(QFile::decodeName(script)));
        struct stat st{};
        QCOMPARE(::stat(script.constData(), &st), 0);
        QCOMPARE(st.st_mode & (S_ISUID | S_ISGID | S_IWOTH | S_IWGRP), mode_t(0));
        QVERIFY(st.st_mode & S_IXUSR);
        QCOMPARE(::stat(QFile::encodeName(out + QStringLiteral("/moded/open")).constData(), &st), 0);
        QCOMPARE(st.st_mode & (S_IWOTH | S_IWGRP), mode_t(0));
        QCOMPARE(::stat(QFile::encodeName(out + QStringLiteral("/moded/open/shut/run2.sh")).constData(), &st), 0);
        QCOMPARE(st.st_mode & (S_ISUID | S_ISGID), mode_t(0));
    }

    void streamArchives_data()
    {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<QString>("extension");
        QTest::newRow("zstd") << "zstd" << ".zst";
        QTest::newRow("brotli") << "brotli" << ".br";
    }

    void streamArchives()
    {
        QFETCH(QString, tool);
        QFETCH(QString, extension);
        const QString program = QStandardPaths::findExecutable(tool);
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL(qPrintable(tool + QStringLiteral(" is not installed")));
            QSKIP("not installed");
        }
        const QString dir = m_tmp.filePath(QStringLiteral("stream-") + tool);
        writeFile(dir + QStringLiteral("/notes.txt"), "stream\n");
        QProcess process;
        process.start(program, {dir + QStringLiteral("/notes.txt")});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
        const QString archive = dir + QStringLiteral("/notes.txt") + extension;
        QVERIFY(QFile::exists(archive));

        // Its one file, named after it.
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(archive));
        QCOMPARE(m_view->model()->rowCount(), 1);
        QCOMPARE(m_view->model()->index(0, 0).data().toString(), QStringLiteral("notes.txt"));

        m_window->testArchive();
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();

        const QString out = dir + QStringLiteral("/out");
        QVERIFY(QDir().mkpath(out));
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
        QCOMPARE(readFile(out + QStringLiteral("/notes.txt/notes.txt")), QByteArray("stream\n"));

        // Again: the file there is kept (Skip, the default).
        writeFile(out + QStringLiteral("/notes.txt/notes.txt"), "mine\n");
        m_window->extractArchive(out, false);
        QVERIFY(!visibleTaskDialog());
        QCOMPARE(readFile(out + QStringLiteral("/notes.txt/notes.txt")), QByteArray("mine\n"));
        // Renamed, with that policy, as 7-Zip names it.
        m_settings->setOverwritePolicy(core::OverwritePolicy::RenameExtracted);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QCOMPARE(readFile(out + QStringLiteral("/notes.txt/notes_1.txt")), QByteArray("stream\n"));
        m_settings->setOverwritePolicy(core::OverwritePolicy::Overwrite);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QCOMPARE(readFile(out + QStringLiteral("/notes.txt/notes.txt")), QByteArray("stream\n"));

        // A broken one fails its test.
        const QString broken = dir + QStringLiteral("/broken.txt") + extension;
        writeFile(broken, "not compressed at all\n");
        m_window->openArchive(broken);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(broken));
        m_window->testArchive();
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(!taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        // 7-Zip's codes are not theirs: 1 is a failure, not a warning.
        QVERIFY2(!taskDialogText().contains(QStringLiteral("Warning")), qPrintable(taskDialogText()));
        QVERIFY2(taskDialogText().contains(tool + QStringLiteral(" failed")),
                 qPrintable(taskDialogText()));
        // The tool's own reason is shown.
        QVERIFY2(taskDialogText().contains(QStringLiteral("broken.txt") + extension),
                 qPrintable(taskDialogText()));
        closeTaskDialog();

        // Overwriting with a broken one keeps the file there.
        m_settings->setOverwritePolicy(core::OverwritePolicy::Overwrite);
        writeFile(out + QStringLiteral("/broken.txt/broken.txt"), "mine\n");
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QCOMPARE(readFile(out + QStringLiteral("/broken.txt/broken.txt")), QByteArray("mine\n"));
        QCOMPARE(QDir(out + QStringLiteral("/broken.txt")).entryList(QDir::Files | QDir::Hidden),
                 QStringList{QStringLiteral("broken.txt")});
        m_settings->setOverwritePolicy(core::OverwritePolicy::Skip);

        // Beside the file it was made from (zstd and brotli keep it): the
        // folder cannot take that file's name.
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(archive));
        m_window->extractArchive(dir, false);
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
        QCOMPARE(readFile(dir + QStringLiteral("/notes.txt_extracted/notes.txt")),
                 QByteArray("stream\n"));

        // Through a link to it.
        const QString link = dir + QStringLiteral("/link") + extension;
        QVERIFY(QFile::link(archive, link));
        m_window->openArchive(link);
        QTRY_COMPARE(m_window->location(), core::archiveLocation(link));
        m_window->testArchive();
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        QVERIFY2(taskDialogText().contains(QStringLiteral("Task successfully completed")),
                 qPrintable(taskDialogText()));
        closeTaskDialog();
        QCOMPARE(readFile(out + QStringLiteral("/link/link")), QByteArray("stream\n"));
    }

    void extractsEverythingIntoNewFolder()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        const QString out = m_tmp.filePath(QStringLiteral("out-all"));
        QDir().mkpath(out);

        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();

        QCOMPARE(readFile(out + QStringLiteral("/plain/dir/a.txt")), QByteArray("hello\n"));
        QCOMPARE(readFile(out + QStringLiteral("/plain/dir/c d.txt")), QByteArray("spaces\n"));
        QCOMPARE(readFile(out + QStringLiteral("/plain/b.txt")), QByteArray("world\n"));
    }

    void extractsOnlySelectedItems()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        QAbstractItemModel *model = m_view->model();
        for (int row = 0; row < model->rowCount(); ++row) {
            const QModelIndex index = model->index(row, 0);
            if (model->data(index, app::ArchiveModel::PathRole).toString() == QStringLiteral("dir/c d.txt"))
                m_view->selectionModel()->select(
                    index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        QCOMPARE(m_view->selectionModel()->selectedRows().size(), 1);
        const QString out = m_tmp.filePath(QStringLiteral("out-selected"));
        QDir().mkpath(out);

        m_window->extractArchive(out, true);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();

        QCOMPARE(readFile(out + QStringLiteral("/plain/dir/c d.txt")), QByteArray("spaces\n"));
        QVERIFY(!QFile::exists(out + QStringLiteral("/plain/dir/a.txt")));
        QVERIFY(!QFile::exists(out + QStringLiteral("/plain/b.txt")));
    }

    // Options > Filters: extraction takes only what they let through, and
    // the status bar says they are on.
    // Review findings: a folder of a tar made up for "./d/f" or "/abs/d/f",
    // and a name that is not UTF-8, were not found by Extract selected,
    // which wrote nothing and said it was done.
    void extractsSelectedOddNames()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("odd"));
        writeFile(dir + QStringLiteral("/src/d/f.txt"), "dot\n");
        writeFile(dir + QStringLiteral("/src/e/g.txt"), "other\n");
        const QByteArray latin = QFile::encodeName(dir + QStringLiteral("/src/")) + "caf\xe9.txt";
        {
            const int fd = ::open(latin.constData(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            QVERIFY(fd >= 0);
            QCOMPARE(::write(fd, "latin\n", 6), ssize_t(6));
            ::close(fd);
        }
        auto tar = [&dir](const QStringList &arguments) {
            QProcess process;
            process.setWorkingDirectory(dir + QStringLiteral("/src"));
            process.start(QStringLiteral("tar"), arguments);
            QVERIFY(process.waitForFinished(30000));
            QCOMPARE(process.exitCode(), 0);
        };
        tar({QStringLiteral("cf"), dir + QStringLiteral("/dot.tar"), QStringLiteral("--no-recursion"),
             QStringLiteral("./d/f.txt"), QStringLiteral("./e/g.txt")});
        tar({QStringLiteral("cPf"), dir + QStringLiteral("/abs.tar"), QStringLiteral("--no-recursion"),
             dir + QStringLiteral("/src/d/f.txt"), dir + QStringLiteral("/src/e/g.txt")});
        {
            QProcess process;
            process.setWorkingDirectory(dir + QStringLiteral("/src"));
            process.start(QStringLiteral("sh"), {QStringLiteral("-c"), QStringLiteral("tar cf ../lat.tar caf*.txt d/f.txt")});
            QVERIFY(process.waitForFinished(30000));
            QCOMPARE(process.exitCode(), 0);
        }
        auto extractRow = [this](const QString &archive, const QString &name, const QString &out, QString &text) {
            m_window->openArchive(archive);
            QTRY_COMPARE(m_window->archivePath(), archive);
            // Browsed to its folder: made-up folders are not in the flat view.
            m_window->findChild<QAction *>(QStringLiteral("flatView"))->setChecked(false);
            const qsizetype slash = name.lastIndexOf(QLatin1Char('/'));
            if (slash > 0) {
                m_window->navigate(core::archiveLocation(archive, name.left(slash)));
                QTRY_COMPARE(m_window->location(), core::archiveLocation(archive, name.left(slash)));
            }
            QAbstractItemModel *model = m_view->model();
            m_view->clearSelection();
            QTRY_VERIFY(model->rowCount() > 0);
            for (int row = 0; row < model->rowCount(); ++row) {
                const QModelIndex index = model->index(row, 0);
                if (model->data(index).toString() == name.mid(slash + 1))
                    m_view->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
            QCOMPARE(m_view->selectionModel()->selectedRows().size(), 1);
            QDir().mkpath(out);
            m_window->extractArchive(out, true);
            QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
            text = taskDialogText();
            closeTaskDialog();
        };
        const QString out = dir + QStringLiteral("/out");
        QString text;
        extractRow(dir + QStringLiteral("/dot.tar"), QStringLiteral("d"), out + QStringLiteral("/1"), text);
        // The contents of the files under a folder, whatever their place
        // (one folder alone is lifted out of the new one).
        auto contents = [](const QString &folder) {
            QList<QByteArray> found;
            QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext())
                found << readFile(it.next());
            return found;
        };
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QCOMPARE(contents(out + QStringLiteral("/1")), QList<QByteArray>{"dot\n"});
        const QString absFolder = core::ArchiveTree::normalized(dir + QStringLiteral("/src/d"));
        extractRow(dir + QStringLiteral("/abs.tar"), absFolder, out + QStringLiteral("/2"), text);
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QCOMPARE(contents(out + QStringLiteral("/2")), QList<QByteArray>{"dot\n"});
        extractRow(dir + QStringLiteral("/lat.tar"), QStringLiteral("caf\uFFFD.txt"), out + QStringLiteral("/3"), text);
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        // Qt lists no name that is not UTF-8: find does.
        QProcess find;
        find.start(QStringLiteral("find"), {out + QStringLiteral("/3"), QStringLiteral("-type"), QStringLiteral("f"),
                                            QStringLiteral("-exec"), QStringLiteral("cat"), QStringLiteral("{}"),
                                            QStringLiteral("+")});
        QVERIFY(find.waitForFinished(30000));
        QCOMPARE(find.readAllStandardOutput(), QByteArray("latin\n"));
    }

    // Review finding: a name that is not UTF-8 is matched with '?', which
    // matched cafe.txt too: with Overwrite, the user's own cafe.txt was
    // replaced though not selected.
    void undecodableNameMatchesItselfOnly()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("lookalike"));
        writeFile(dir + QStringLiteral("/src/cafe.txt"), "plain\n");
        writeFile(dir + QStringLiteral("/src/sub/cafe.txt"), "sub\n");
        writeRaw(QFile::encodeName(dir + QStringLiteral("/src/")) + "caf\xe9.txt", "latin\n");
        tarIn(dir + QStringLiteral("/src"), QStringLiteral("tar cf ../look.tar caf*.txt sub"));
        m_settings->setOverwritePolicy(core::OverwritePolicy::Overwrite);
        const QString out = dir + QStringLiteral("/out");
        writeFile(out + QStringLiteral("/look/cafe.txt"), "mine\n");
        m_window->openArchive(dir + QStringLiteral("/look.tar"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/look.tar"));
        QTRY_VERIFY(selectRows({QStringLiteral("caf�.txt")}));
        m_window->extractArchive(out, true);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        const QString text = taskDialogText();
        closeTaskDialog();
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QCOMPARE(readFile(out + QStringLiteral("/look/cafe.txt")), QByteArray("mine\n"));
        QCOMPARE(readRaw(QFile::encodeName(out + QStringLiteral("/look/")) + "caf\xe9.txt"), QByteArray("latin\n"));
        QVERIFY(!QFileInfo::exists(out + QStringLiteral("/look/sub")));

        // The folder sub selected with it: its cafe.txt is not left out.
        const QString out2 = dir + QStringLiteral("/out2");
        QTRY_VERIFY(selectRows({QStringLiteral("caf�.txt"), QStringLiteral("sub")}));
        m_window->extractArchive(out2, true);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QCOMPARE(readFile(out2 + QStringLiteral("/look/sub/cafe.txt")), QByteArray("sub\n"));
        QVERIFY(!QFileInfo::exists(out2 + QStringLiteral("/look/cafe.txt")));
    }

    // Review finding: with a name that is not UTF-8 selected, a name with
    // '*' or '?' was refused with "turn the filters off", filters being
    // off.
    void undecodableWithWildcardNamesIsRefusedRightly()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("undecwild"));
        writeFile(dir + QStringLiteral("/src/a*b.txt"), "star\n");
        writeRaw(QFile::encodeName(dir + QStringLiteral("/src/")) + "caf\xe9.txt", "latin\n");
        tarIn(dir + QStringLiteral("/src"), QStringLiteral("tar cf '../w?ld.tar' caf*.txt 'a*b.txt'"));
        const QString archive = dir + QStringLiteral("/w?ld.tar");
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->archivePath(), archive);
        const QString out = dir + QStringLiteral("/out");
        QDir().mkpath(out);
        auto refused = [this, &out]() {
            QString warned;
            whenShown<QMessageBox>([&warned](QMessageBox *box) {
                warned = box->text();
                box->accept();
            });
            m_window->extractArchive(out, true);
            [&]() { QTRY_VERIFY(!warned.isEmpty()); }();
            return warned;
        };
        QTRY_VERIFY(selectRows({QStringLiteral("caf�.txt")}));
        QString warned = refused();
        QVERIFY2(warned.contains(archive) && !warned.contains(QStringLiteral("filters")), qPrintable(warned));
        QVERIFY(QDir(out).isEmpty());
    }

    // Review finding: matching names that are not UTF-8 ran on the GUI
    // thread, where a slow match froze the window. It runs in another
    // thread while the window goes on; past a moment a dialog shows, whose
    // Cancel stops it, and nothing is extracted. (Made slow by the hook: it
    // waits for Cancel.)
    void slowLookAlikesCanBeCancelled()
    {
        const QString out = openUndecodable(QStringLiteral("slowlook"));
        app::MainWindow::lookAlikesHookForTests = [](const std::atomic<bool> &stop) {
            // At most a minute: a test gone wrong still ends.
            const QDeadlineTimer deadline(60000);
            while (!stop && !deadline.hasExpired())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
        int ticks = 0;
        QTimer ticker;
        connect(&ticker, &QTimer::timeout, this, [&ticks]() { ++ticks; });
        ticker.start(10);
        int ticksWhenShown = -1;
        QString label;
        bool windowModal = false;
        bool messageShown = false;
        whenShown<QMessageBox>([&messageShown](QMessageBox *box) {
            messageShown = true;
            box->accept();
        });
        whenShown<QProgressDialog>([&](QProgressDialog *progress) {
            ticksWhenShown = ticks;
            label = progress->labelText();
            windowModal = progress->windowModality() == Qt::WindowModal;
            // A moment more, the window still going, then Cancel.
            QTimer::singleShot(100, progress, [progress]() {
                if (auto *cancel = progress->findChild<QPushButton *>())
                    cancel->click();
            });
        });
        m_window->extractArchive(out, true);
        const int ticksAfter = ticks;
        app::MainWindow::lookAlikesHookForTests = nullptr;
        // Shown after some 400 ms of the window going on, and it went on.
        QVERIFY2(ticksWhenShown >= 10, qPrintable(QString::number(ticksWhenShown)));
        QVERIFY2(ticksAfter > ticksWhenShown + 3,
                 qPrintable(QStringLiteral("%1 %2").arg(ticksWhenShown).arg(ticksAfter)));
        QVERIFY2(label.contains(QStringLiteral("UTF-8")), qPrintable(label));
        QVERIFY(windowModal);
        QTest::qWait(100);
        QVERIFY(!messageShown);
        QVERIFY(!visibleTaskDialog());
        QVERIFY(QDir(out).isEmpty());
        QVERIFY2(m_window->statusBar()->currentMessage().contains(QStringLiteral("cancelled")),
                 qPrintable(m_window->statusBar()->currentMessage()));
    }

    // Review finding: Cancel hid the dialog at once, the match going on a
    // moment, and the window went on meanwhile: a second extraction could
    // start inside the first, whose "cancelled" note then took the
    // second's place. The window waits for the match to end (taking no
    // clicks or keys), another extraction refused quietly meanwhile, then
    // notes it; one after starts. (The hook goes on 800 ms after Cancel.)
    void cancelWaitsForTheMatchToEnd()
    {
        const QString out = openUndecodable(QStringLiteral("lingering"));
        const QString second = m_tmp.filePath(QStringLiteral("lingering/second"));
        QVERIFY(QDir().mkpath(second));
        std::atomic<bool> ended(false);
        app::MainWindow::lookAlikesHookForTests = [&ended](const std::atomic<bool> &stop) {
            const QDeadlineTimer deadline(10000);
            while (!stop && !deadline.hasExpired())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            std::this_thread::sleep_for(std::chrono::milliseconds(800));
            ended = true;
        };
        bool secondTried = false;
        bool endedWhenTried = true;
        whenShown<QProgressDialog>([&](QProgressDialog *progress) {
            QTimer::singleShot(100, progress, [&, progress]() {
                if (auto *cancel = progress->findChild<QPushButton *>())
                    cancel->click();
                // Another extraction while the match ends.
                QTimer::singleShot(100, m_watchers.get(), [&]() {
                    secondTried = true;
                    endedWhenTried = ended;
                    m_window->extractArchive(second, false);
                });
            });
        });
        // Each note, and whether the match had ended then.
        QList<std::pair<QString, bool>> notes;
        connect(m_window->statusBar(), &QStatusBar::messageChanged, m_watchers.get(),
                [&notes, &ended](const QString &message) {
                    if (!message.isEmpty())
                        notes.append({message, bool(ended)});
                });
        m_window->extractArchive(out, true);
        QVERIFY(ended);
        QVERIFY(secondTried);
        QVERIFY(!endedWhenTried);
        QTest::qWait(200);
        QVERIFY(!visibleTaskDialog());
        QVERIFY(QDir(out).isEmpty());
        QVERIFY(QDir(second).isEmpty());
        QVERIFY2(notes.size() == 1 && notes.first().first.contains(QStringLiteral("cancelled"))
                     && notes.first().second,
                 qPrintable(notes.isEmpty() ? QStringLiteral("none") : notes.last().first));
        QVERIFY2(m_window->statusBar()->currentMessage().contains(QStringLiteral("cancelled")),
                 qPrintable(m_window->statusBar()->currentMessage()));
        // Once ended, another starts.
        app::MainWindow::lookAlikesHookForTests = nullptr;
        m_window->extractArchive(second, false);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QVERIFY(!QDir(second).isEmpty());
    }

    // Review finding: the window closed (by the window manager) while the
    // match went on, and once it ended the extraction started, CeaZip
    // quitting. Closing it stops the match, nothing is extracted, and it
    // closes once the match has stopped. (The hook takes 3 s unless
    // stopped.)
    void closingWhileMatchingExtractsNothing()
    {
        const QString out = openUndecodable(QStringLiteral("closing"));
        std::atomic<bool> ended(false);
        app::MainWindow::lookAlikesHookForTests = [&ended](const std::atomic<bool> &stop) {
            const QDeadlineTimer deadline(3000);
            while (!stop && !deadline.hasExpired())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ended = true;
        };
        bool progressShown = false;
        whenShown<QProgressDialog>([&progressShown](QProgressDialog *) { progressShown = true; });
        bool closing = false;
        QTimer::singleShot(100, m_watchers.get(), [this, &closing]() {
            closing = true;
            m_window->close();
        });
        QElapsedTimer timer;
        timer.start();
        m_window->extractArchive(out, true);
        QVERIFY(closing);
        QVERIFY(ended);
        // Stopped, not ended by itself.
        QVERIFY2(timer.elapsed() < 2000, qPrintable(QString::number(timer.elapsed())));
        QTRY_VERIFY(!m_window->isVisible());
        QTest::qWait(300);
        QVERIFY(!visibleTaskDialog());
        QVERIFY(!progressShown);
        QVERIFY(QDir(out).isEmpty());
    }

    // The close prompt for files opened from archives and changed since
    // comes as ever, once the match has stopped; its Cancel keeps the
    // window, nothing extracted.
    void closingWhileMatchingAsksAboutChangedFiles()
    {
        UrlRecorder desktop;
        QDesktopServices::setUrlHandler(QStringLiteral("file"), &desktop, "open");
        const auto unset = qScopeGuard([]() { QDesktopServices::unsetUrlHandler(QStringLiteral("file")); });
        const QString out = openUndecodable(QStringLiteral("closingasks"));
        // cafe.txt opened, then changed.
        QModelIndex plain;
        for (int row = 0; row < m_view->model()->rowCount(); ++row) {
            const QModelIndex index = m_view->model()->index(row, 0);
            if (index.data(app::ArchiveModel::PathRole).toString() == QStringLiteral("cafe.txt"))
                plain = index;
        }
        QVERIFY(plain.isValid());
        emit m_view->activated(plain);
        QTRY_COMPARE(desktop.urls.size(), 1);
        QTRY_VERIFY(!visibleTaskDialog());
        const QString opened = desktop.urls.first().toLocalFile();
        writeFile(opened, "edited\n");
        {
            QFile file(opened);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(10), QFileDevice::FileModificationTime));
        }
        QVERIFY(selectRows({QStringLiteral("caf\uFFFD.txt")}));
        std::atomic<bool> ended(false);
        app::MainWindow::lookAlikesHookForTests = [&ended](const std::atomic<bool> &stop) {
            const QDeadlineTimer deadline(3000);
            while (!stop && !deadline.hasExpired())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ended = true;
        };
        int asked = 0;
        bool endedWhenAsked = false;
        whenShown<QMessageBox>([&](QMessageBox *box) {
            ++asked;
            endedWhenAsked = ended;
            box->button(QMessageBox::Cancel)->click();
        });
        QTimer::singleShot(100, m_watchers.get(), [this]() { m_window->close(); });
        m_window->extractArchive(out, true);
        QTRY_COMPARE(asked, 1);
        QVERIFY(endedWhenAsked);
        QTest::qWait(200);
        QCOMPARE(asked, 1);
        QVERIFY(m_window->isVisible());
        QVERIFY(!visibleTaskDialog());
        QVERIFY(QDir(out).isEmpty());
        QVERIFY2(m_window->statusBar()->currentMessage().contains(QStringLiteral("cancelled")),
                 qPrintable(m_window->statusBar()->currentMessage()));
    }

    // A quick match shows nothing, and extracts as before.
    void quickLookAlikesShowNothing()
    {
        const QString out = openUndecodable(QStringLiteral("quicklook"));
        app::MainWindow::lookAlikesHookForTests = [](const std::atomic<bool> &) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        };
        bool progressShown = false;
        whenShown<QProgressDialog>([&progressShown](QProgressDialog *) { progressShown = true; });
        m_window->extractArchive(out, true);
        app::MainWindow::lookAlikesHookForTests = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        const QString text = taskDialogText();
        closeTaskDialog();
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QVERIFY(!progressShown);
        QCOMPARE(readRaw(QFile::encodeName(out + QStringLiteral("/look/")) + "caf\xe9.txt"), QByteArray("latin\n"));
        QVERIFY(!QFileInfo::exists(out + QStringLiteral("/look/cafe.txt")));
    }

    // Review finding: a fixed bound on the work refused selections of many
    // names that are not UTF-8, much alike, which take a fraction of a
    // second: here every name of 9 letters of "a", "b" and Latin-1 "\xe9",
    // all selected (each '?' matching thousands), in a folder of photos
    // with names in Latin-1 too. All are extracted.
    void manyUndecodableLookAlikesAreExtracted()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("toomany"));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/src")));
        const QByteArray src = QFile::encodeName(dir + QStringLiteral("/src/"));
        const QByteArray letters("ab\xe9");
        int total = 1;
        for (int c = 0; c < 9; ++c)
            total *= 3;
        for (int i = 0; i < total; ++i) {
            QByteArray name;
            for (int c = 0, v = i; c < 9; ++c, v /= 3)
                name += letters.at(v % 3);
            writeRaw(src + name, "x");
        }
        QVERIFY(QDir().mkpath(QString::fromLatin1(src) + QStringLiteral("photos")));
        for (int i = 0; i < 3000; ++i)
            writeRaw(src + "photos/DSC_" + QByteArray::number(10000 + i) + " \xdc" "bersicht.jpg", "p");
        tarIn(dir + QStringLiteral("/src"), QStringLiteral("tar cf ../many.tar *"));
        const QString archive = dir + QStringLiteral("/many.tar");
        m_window->openArchive(archive);
        QTRY_COMPARE_WITH_TIMEOUT(m_window->archivePath(), archive, 60000);
        // And the folder photos.
        QTRY_COMPARE_WITH_TIMEOUT(m_view->model()->rowCount(), total + 3000 + 1, 60000);
        m_view->selectAll();
        const QString out = dir + QStringLiteral("/out");
        QDir().mkpath(out);
        QString warned;
        whenShown<QMessageBox>([&warned](QMessageBox *box) {
            warned = box->text();
            box->accept();
        });
        m_window->extractArchive(out, true);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished() || !warned.isEmpty(), 120000);
        QVERIFY2(warned.isEmpty(), qPrintable(warned));
        const QString text = taskDialogText();
        closeTaskDialog();
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        // Qt lists no name that is not UTF-8: find counts them.
        QProcess find;
        find.start(QStringLiteral("find"), {out, QStringLiteral("-type"), QStringLiteral("f")});
        QVERIFY(find.waitForFinished(30000));
        QCOMPARE(find.readAllStandardOutput().count('\n'), total + 3000);
    }

    // Review finding: with "./d/f1" and "d/f2" in one tar, Extract selected
    // of d asked 7-Zip for "./d" alone: f2 was left out, and it said done.
    void extractsFolderOfMixedSpellings()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("mixed"));
        writeFile(dir + QStringLiteral("/src/d/f1.txt"), "one\n");
        writeFile(dir + QStringLiteral("/src/d/f2.txt"), "two\n");
        QProcess process;
        process.setWorkingDirectory(dir + QStringLiteral("/src"));
        process.start(QStringLiteral("tar"), {QStringLiteral("cf"), dir + QStringLiteral("/mixed.tar"),
                                              QStringLiteral("--no-recursion"), QStringLiteral("./d/f1.txt"),
                                              QStringLiteral("d/f2.txt")});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
        m_window->openArchive(dir + QStringLiteral("/mixed.tar"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/mixed.tar"));
        m_window->findChild<QAction *>(QStringLiteral("flatView"))->setChecked(false);
        QAbstractItemModel *model = m_view->model();
        QTRY_COMPARE(model->rowCount(), 1);
        m_view->selectAll();
        const QString out = dir + QStringLiteral("/out");
        QDir().mkpath(out);
        m_window->extractArchive(out, true);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        const QString text = taskDialogText();
        closeTaskDialog();
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QCOMPARE(readFile(out + QStringLiteral("/mixed/d/f1.txt")), QByteArray("one\n"));
        QCOMPARE(readFile(out + QStringLiteral("/mixed/d/f2.txt")), QByteArray("two\n"));
    }

    // Review finding: the same with "d/" listed in the tar too: -i!d found
    // d/f1 alone, and it said done. Spelled more ways than kept, it is
    // refused instead.
    void extractsListedFolderOfMixedSpellings()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("mixedlisted"));
        writeFile(dir + QStringLiteral("/src/d/f1.txt"), "one\n");
        writeFile(dir + QStringLiteral("/src/d/f2.txt"), "two\n");
        tarIn(dir + QStringLiteral("/src"), QStringLiteral("tar cf ../m.tar --no-recursion d d/f1.txt ./d/f2.txt"));
        m_window->openArchive(dir + QStringLiteral("/m.tar"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/m.tar"));
        m_window->findChild<QAction *>(QStringLiteral("flatView"))->setChecked(false);
        QTRY_COMPARE(m_view->model()->rowCount(), 1);
        m_view->selectAll();
        const QString out = dir + QStringLiteral("/out");
        QDir().mkpath(out);
        m_window->extractArchive(out, true);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        const QString text = taskDialogText();
        closeTaskDialog();
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QCOMPARE(readFile(out + QStringLiteral("/m/d/f1.txt")), QByteArray("one\n"));
        QCOMPARE(readFile(out + QStringLiteral("/m/d/f2.txt")), QByteArray("two\n"));

        QString many = QStringLiteral("tar cf ../many.tar --no-recursion d");
        for (int i = 0; i < 10; ++i)
            many += QLatin1Char(' ') + QStringLiteral("./").repeated(i) + QStringLiteral("d/f1.txt");
        tarIn(dir + QStringLiteral("/src"), many);
        m_window->openArchive(dir + QStringLiteral("/many.tar"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/many.tar"));
        QTRY_COMPARE(m_view->model()->rowCount(), 1);
        m_view->selectAll();
        QString warned;
        whenShown<QMessageBox>([&warned](QMessageBox *box) {
            warned = box->text();
            box->accept();
        });
        const QString out2 = dir + QStringLiteral("/out2");
        QDir().mkpath(out2);
        m_window->extractArchive(out2, true);
        QTRY_VERIFY(!warned.isEmpty());
        QVERIFY2(warned.contains(QStringLiteral("whole archive")), qPrintable(warned));
        QVERIFY(QDir(out2).isEmpty());
    }

    // Review finding: with "./d/" and "d/" both listed, the flat view's
    // second row for d was not the tree's folder: Extract selected of it
    // asked for "d/" alone, extracted d/f1, and said done.
    void extractsFolderListedAgain()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("listedagain"));
        writeFile(dir + QStringLiteral("/src/d/f1.txt"), "one\n");
        writeFile(dir + QStringLiteral("/src/d/f2.txt"), "two\n");
        tarIn(dir + QStringLiteral("/src"), QStringLiteral("tar cf ../a.tar --no-recursion ./d d d/f1.txt ./d/f2.txt"));
        m_window->openArchive(dir + QStringLiteral("/a.tar"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/a.tar"));
        m_window->findChild<QAction *>(QStringLiteral("flatView"))->setChecked(true);
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        QVERIFY(selectRows({QStringLiteral("d")}) || selectRows({QStringLiteral("d/")}));
        const QString out = dir + QStringLiteral("/out");
        QDir().mkpath(out);
        m_window->extractArchive(out, true);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        const QString text = taskDialogText();
        closeTaskDialog();
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QCOMPARE(readFile(out + QStringLiteral("/a/d/f1.txt")), QByteArray("one\n"));
        QCOMPARE(readFile(out + QStringLiteral("/a/d/f2.txt")), QByteArray("two\n"));
    }

    // PeaZip's tar_atomic: a compressed tarball extracts to its files, not
    // to the tar inside; and its removeintdir: one folder alone in the new
    // folder is not nested in it.
    void tarballsExtractInOneGo()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("tarball"));
        writeFile(dir + QStringLiteral("/src/proj/a.txt"), "a\n");
        writeFile(dir + QStringLiteral("/src/proj/sub/b.txt"), "b\n");
        QProcess process;
        process.setWorkingDirectory(dir + QStringLiteral("/src"));
        process.start(QStringLiteral("tar"), {QStringLiteral("czf"), dir + QStringLiteral("/proj.tar.gz"), QStringLiteral("proj")});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
        m_window->openArchive(dir + QStringLiteral("/proj.tar.gz"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/proj.tar.gz"));
        const QString out = dir + QStringLiteral("/out");
        QDir().mkpath(out);
        m_window->extractArchive(out, false);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(out + QStringLiteral("/proj/sub/b.txt")), 30000);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QCOMPARE(readFile(out + QStringLiteral("/proj/a.txt")), QByteArray("a\n"));
        QCOMPARE(QDir(out).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden), QStringList{"proj"});
        QCOMPARE(QDir(out + QStringLiteral("/proj")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden),
                 (QStringList{"a.txt", "sub"}));

        // One folder of another name: moved up in place of the new folder.
        sevenZip({QStringLiteral("a"), dir + QStringLiteral("/release.zip"), dir + QStringLiteral("/src/proj")});
        m_window->openArchive(dir + QStringLiteral("/release.zip"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/release.zip"));
        const QString out2 = dir + QStringLiteral("/out2");
        QDir().mkpath(out2);
        m_window->extractArchive(out2, false);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QTRY_COMPARE(QDir(out2).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden), QStringList{"proj"});
        QCOMPARE(readFile(out2 + QStringLiteral("/proj/sub/b.txt")), QByteArray("b\n"));
        // Again: that name is taken now, so it stays in its own folder.
        m_window->extractArchive(out2, false);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QTRY_COMPARE(readFile(out2 + QStringLiteral("/release/proj/a.txt")), QByteArray("a\n"));
    }

    // Review finding: with Skip, 7-Zip left the user's own x.tar alone in
    // out/x, and CeaZip then extracted that and removed it. Only a tar this
    // extraction wrote is extracted further.
    void ownTarIsNotUntarred()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("owntar"));
        writeFile(dir + QStringLiteral("/src/new.txt"), "new\n");
        writeFile(dir + QStringLiteral("/mine/own.txt"), "own\n");
        auto tar = [](const QString &folder, const QStringList &arguments) {
            QProcess process;
            process.setWorkingDirectory(folder);
            process.start(QStringLiteral("tar"), arguments);
            QVERIFY(process.waitForFinished(30000));
            QCOMPARE(process.exitCode(), 0);
        };
        tar(dir + QStringLiteral("/src"), {QStringLiteral("cf"), dir + QStringLiteral("/x.tar"), QStringLiteral("new.txt")});
        tar(dir, {QStringLiteral("czf"), dir + QStringLiteral("/x.tar.gz"), QStringLiteral("x.tar")});
        tar(dir + QStringLiteral("/mine"), {QStringLiteral("cf"), dir + QStringLiteral("/own.tar"), QStringLiteral("own.txt")});
        const QByteArray own = readFile(dir + QStringLiteral("/own.tar"));
        m_window->openArchive(dir + QStringLiteral("/x.tar.gz"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/x.tar.gz"));
        auto extract = [this, &dir](const QString &out, core::OverwritePolicy policy) {
            QVERIFY(QDir().mkpath(out + QStringLiteral("/x")));
            QVERIFY(QFile::copy(dir + QStringLiteral("/own.tar"), out + QStringLiteral("/x/x.tar")));
            m_settings->setOverwritePolicy(policy);
            m_window->extractArchive(out, false);
            QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
            closeTaskDialog();
            // Any second extraction (of the tar) done too.
            QTest::qWait(500);
            QTRY_VERIFY_WITH_TIMEOUT(!visibleTaskDialog() || taskDialogFinished(), 30000);
            closeTaskDialog();
        };
        const QString skipped = dir + QStringLiteral("/out1");
        extract(skipped, core::OverwritePolicy::Skip);
        QCOMPARE(readFile(skipped + QStringLiteral("/x/x.tar")), own);
        QVERIFY(!QFileInfo::exists(skipped + QStringLiteral("/x/own.txt")));
        const QString renamed = dir + QStringLiteral("/out2");
        extract(renamed, core::OverwritePolicy::RenameExisting);
        QCOMPARE(readFile(renamed + QStringLiteral("/x/x_1.tar")), own);
        QVERIFY(!QFileInfo::exists(renamed + QStringLiteral("/x/own.txt")));
    }

    // Review finding: a file with the new folder's name there (notes.txt
    // beside notes.txt.gz, gzip -k) made 7-Zip fail; it gets another name.
    void outputFolderTakenByAFile()
    {
        const QString dir = m_tmp.filePath(QStringLiteral("taken"));
        writeFile(dir + QStringLiteral("/notes.txt"), "notes\n");
        QProcess process;
        process.start(QStringLiteral("gzip"), {QStringLiteral("-k"), dir + QStringLiteral("/notes.txt")});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
        m_window->openArchive(dir + QStringLiteral("/notes.txt.gz"));
        QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/notes.txt.gz"));
        m_window->extractArchive(dir, false);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        const QString text = taskDialogText();
        closeTaskDialog();
        QVERIFY2(text.contains(QStringLiteral("Task successfully completed")), qPrintable(text));
        QCOMPARE(readFile(dir + QStringLiteral("/notes.txt_extracted/notes.txt")), QByteArray("notes\n"));
    }

    void filtersApplyToExtraction()
    {
        whenShown<app::FiltersDialog>([](app::FiltersDialog *dialog) {
            dialog->findChild<QCheckBox *>(QStringLiteral("useFilters"))->setChecked(true);
            dialog->findChild<QPlainTextEdit *>(QStringLiteral("exclude"))->setPlainText(QStringLiteral("c d.txt"));
            dialog->accept();
        });
        m_window->findChild<QAction *>(QStringLiteral("filters"))->trigger();
        QTRY_VERIFY(m_settings->filters().active());
        auto *marker = m_window->findChild<QLabel *>(QStringLiteral("filtersMarker"));
        QVERIFY(marker && !marker->isHidden());

        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        const QString out = m_tmp.filePath(QStringLiteral("out-filtered"));
        QDir().mkpath(out);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QCOMPARE(readFile(out + QStringLiteral("/plain/dir/a.txt")), QByteArray("hello\n"));
        QVERIFY(!QFile::exists(out + QStringLiteral("/plain/dir/c d.txt")));
    }

    // Selected names with wildcards cannot be told from patterns once
    // filters are on: refused, not mistaken.
    void filtersRefuseSelectedWildcardNames()
    {
        core::Filters filters;
        filters.enabled = true;
        filters.exclude = {QStringLiteral("*.log")};
        m_settings->setFilters(filters);
        const QString src = m_tmp.filePath(QStringLiteral("wild2"));
        writeFile(src + QStringLiteral("/a*.txt"), "star\n");
        writeFile(src + QStringLiteral("/ab.txt"), "plain\n");
        const QString archive = m_tmp.filePath(QStringLiteral("wild2.7z"));
        sevenZip({QStringLiteral("a"), archive, src + QStringLiteral("/a*.txt"), src + QStringLiteral("/ab.txt"),
                  QStringLiteral("-spd")});
        m_window->openArchive(archive);
        QTRY_COMPARE(m_view->model()->rowCount(), 2);
        m_view->selectAll();
        QString warned;
        whenShown<QMessageBox>([&warned](QMessageBox *box) {
            warned = box->text();
            box->accept();
        });
        const QString out = m_tmp.filePath(QStringLiteral("out-wild2"));
        QDir().mkpath(out);
        m_window->extractArchive(out, true);
        QTRY_VERIFY(!warned.isEmpty());
        QVERIFY(!QFile::exists(out + QStringLiteral("/wild2")));

        // The archive's own name too: "wild?.7z" would also be wildX.7z.
        const QString named = m_tmp.filePath(QStringLiteral("wild?.7z"));
        QVERIFY(QFile::copy(m_tmp.filePath(QStringLiteral("plain.7z")), named));
        m_window->openArchive(named);
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        warned.clear();
        whenShown<QMessageBox>([&warned](QMessageBox *box) {
            warned = box->text();
            box->accept();
        });
        m_window->extractArchive(out, false);
        QTRY_VERIFY(warned.contains(QStringLiteral("wild?.7z")));
        QVERIFY(!QFile::exists(out + QStringLiteral("/wild_")));
        QVERIFY(QDir(out).isEmpty());
    }

    void extractsSelectedNameWithWildcards()
    {
        // '*' in a name is that character, not a pattern matching ab.txt.
        const QString src = m_tmp.filePath(QStringLiteral("wild"));
        writeFile(src + QStringLiteral("/a*.txt"), "star\n");
        writeFile(src + QStringLiteral("/ab.txt"), "plain\n");
        const QString archive = m_tmp.filePath(QStringLiteral("wild.7z"));
        sevenZip({QStringLiteral("a"), archive, src + QStringLiteral("/a*.txt"),
                  src + QStringLiteral("/ab.txt"), QStringLiteral("-spd")});
        m_window->openArchive(archive);
        QTRY_COMPARE(m_view->model()->rowCount(), 2);
        QAbstractItemModel *model = m_view->model();
        for (int row = 0; row < model->rowCount(); ++row) {
            const QModelIndex index = model->index(row, 0);
            if (model->data(index, app::ArchiveModel::PathRole).toString() == QStringLiteral("a*.txt"))
                m_view->selectionModel()->select(
                    index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        QCOMPARE(m_view->selectionModel()->selectedRows().size(), 1);
        const QString out = m_tmp.filePath(QStringLiteral("out-wild"));
        QDir().mkpath(out);

        m_window->extractArchive(out, true);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();

        QCOMPARE(readFile(out + QStringLiteral("/wild/a*.txt")), QByteArray("star\n"));
        QVERIFY(!QFile::exists(out + QStringLiteral("/wild/ab.txt")));
    }

    void asksPasswordBeforeExtractingEncryptedItems()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("locked.zip")));
        // Zip lists without a password; only the contents are encrypted.
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        bool asked = false;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            asked = true;
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        const QString out = m_tmp.filePath(QStringLiteral("out-locked"));
        QDir().mkpath(out);

        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();

        QVERIFY(asked);
        QCOMPARE(readFile(out + QStringLiteral("/locked/b.txt")), QByteArray("world\n"));
    }

    void wrongContentsPasswordIsNotKept()
    {
        // Review finding: a mistyped Extract password was cached with the
        // listing and reused after leaving and re-opening the archive.
        const QString archive = m_tmp.filePath(QStringLiteral("locked.zip"));
        m_window->openArchive(archive);
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        int asked = 0;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("wrong"), {}, {}});
            dialog->accept();
        });
        const QString out = m_tmp.filePath(QStringLiteral("out-wrong"));
        QDir().mkpath(out);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QCOMPARE(asked, 1);

        // Leave and come back: the listing is reused, the password is not.
        m_window->goUp();
        QTRY_VERIFY(!m_window->location().isInArchive());
        m_window->goBack();
        QTRY_COMPARE(m_window->archivePath(), archive);
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->reject();
        });
        m_window->extractArchive(out, false);
        QTRY_COMPARE(asked, 2);

        // Opening it again from the Open dialog asks again too.
        m_window->openArchive(archive);
        QTRY_COMPARE(m_window->archivePath(), archive);
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->reject();
        });
        m_window->extractArchive(out, false);
        QTRY_COMPARE(asked, 3);
    }

    // Review finding: once a mistyped password failed, Extract and Test
    // sent it again and again, never asking.
    void wrongContentsPasswordAsksAgain()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("locked.zip")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        int asked = 0;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("wrong"), {}, {}});
            dialog->accept();
        });
        const QString out = m_tmp.filePath(QStringLiteral("out-again"));
        QDir().mkpath(out);
        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QCOMPARE(asked, 1);
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("wrong"), {}, {}});
            dialog->accept();
        });
        m_window->testArchive();
        QTRY_COMPARE(asked, 2);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        // Elsewhere: the failed try left empty files, which Skip keeps.
        const QString right = m_tmp.filePath(QStringLiteral("out-right"));
        QDir().mkpath(right);
        m_window->extractArchive(right, false);
        QTRY_COMPARE(asked, 3);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();
        QCOMPARE(readFile(right + QStringLiteral("/locked/b.txt")), QByteArray("world\n"));
    }

    void passwordFromOpeningIsReusedForExtracting()
    {
        int asked = 0;
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->setSecret(core::Secret{QStringLiteral("pw"), {}, {}});
            dialog->accept();
        });
        m_window->openArchive(m_tmp.filePath(QStringLiteral("hidden.7z")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        QCOMPARE(asked, 1);
        // Any further question would be refused.
        whenShown<app::PasswordDialog>([&asked](app::PasswordDialog *dialog) {
            ++asked;
            dialog->reject();
        });
        const QString out = m_tmp.filePath(QStringLiteral("out-hidden"));
        QDir().mkpath(out);

        m_window->extractArchive(out, false);
        QTRY_VERIFY(taskDialogFinished());
        closeTaskDialog();

        QCOMPARE(asked, 1);
        QCOMPARE(readFile(out + QStringLiteral("/hidden/dir/a.txt")), QByteArray("hello\n"));
    }

    // Review finding: 7-Zip puts the archive's name for a '*' in its output
    // folder, so the files went to another folder than the one shown.
    void starInOutputFolderIsRefused()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        QTRY_COMPARE(m_window->archivePath(), m_tmp.filePath(QStringLiteral("plain.7z")));
        const QString out = m_tmp.filePath(QStringLiteral("a*b"));
        QDir().mkpath(out);
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text();
            box->accept();
        });
        m_window->extractArchive(out, false);
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY2(shown.contains(QStringLiteral("*")), qPrintable(shown));
        QVERIFY(!visibleTaskDialog());
        QCOMPARE(QDir(out).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList());
    }

    void extractUsesOverwritePolicy()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        const QString out = m_tmp.filePath(QStringLiteral("out-policy"));
        QDir().mkpath(out);
        const QString extracted = out + QStringLiteral("/plain/b.txt");
        auto extract = [&]() {
            m_window->extractArchive(out, false);
            QTRY_VERIFY(taskDialogFinished());
            closeTaskDialog();
        };

        extract();
        QCOMPARE(readFile(extracted), QByteArray("world\n"));
        writeFile(extracted, "changed\n");

        m_settings->setOverwritePolicy(core::OverwritePolicy::Skip);
        extract();
        QCOMPARE(readFile(extracted), QByteArray("changed\n"));

        m_settings->setOverwritePolicy(core::OverwritePolicy::Overwrite);
        extract();
        QCOMPARE(readFile(extracted), QByteArray("world\n"));
    }

    void cancelledPasswordDoesNotExtract()
    {
        m_window->openArchive(m_tmp.filePath(QStringLiteral("locked.zip")));
        QTRY_COMPARE(m_view->model()->rowCount(), 4);
        whenShown<app::PasswordDialog>([](app::PasswordDialog *dialog) { dialog->reject(); });
        const QString out = m_tmp.filePath(QStringLiteral("out-cancelled"));
        QDir().mkpath(out);

        m_window->extractArchive(out, false);
        QTest::qWait(300);
        QVERIFY(!visibleTaskDialog());
        QVERIFY(!QFile::exists(out + QStringLiteral("/locked")));
    }

    void reportsMissingSevenZip()
    {
        const QByteArray savedPath = qgetenv("PATH");
        qputenv("PATH", QFile::encodeName(m_tmp.filePath(QStringLiteral("no-bin"))));
        QString shown;
        whenShown<QMessageBox>([&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        });
        m_window->openArchive(m_tmp.filePath(QStringLiteral("plain.7z")));
        QTRY_VERIFY(!shown.isEmpty());
        qputenv("PATH", savedPath);
        QVERIFY2(shown.contains(QStringLiteral("7-Zip")), qPrintable(shown));
        QVERIFY(m_window->archivePath().isEmpty());
    }

private:
    // Selects the rows of these paths (flat view); false if one is not
    // there.
    bool selectRows(const QStringList &paths)
    {
        m_view->clearSelection();
        QAbstractItemModel *model = m_view->model();
        int found = 0;
        for (int row = 0; row < model->rowCount(); ++row) {
            const QModelIndex index = model->index(row, 0);
            if (paths.contains(model->data(index, app::ArchiveModel::PathRole).toString())) {
                m_view->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
                ++found;
            }
        }
        return found == paths.size();
    }

    // A file by its name in bytes (Qt reads names as UTF-8 only).
    // A tar of caf\xe9.txt (Latin-1) and cafe.txt in a folder named name,
    // open, with the first selected; the folder to extract into.
    QString openUndecodable(const QString &name)
    {
        const QString dir = m_tmp.filePath(name);
        writeFile(dir + QStringLiteral("/src/cafe.txt"), "plain\n");
        writeRaw(QFile::encodeName(dir + QStringLiteral("/src/")) + "caf\xe9.txt", "latin\n");
        tarIn(dir + QStringLiteral("/src"), QStringLiteral("tar cf ../look.tar caf*.txt"));
        m_window->openArchive(dir + QStringLiteral("/look.tar"));
        [&]() { QTRY_COMPARE(m_window->archivePath(), dir + QStringLiteral("/look.tar")); }();
        [&]() { QTRY_VERIFY(selectRows({QStringLiteral("caf\uFFFD.txt")})); }();
        const QString out = dir + QStringLiteral("/out");
        QDir().mkpath(out);
        return out;
    }

    static void writeRaw(const QByteArray &path, const QByteArray &data)
    {
        const int fd = ::open(path.constData(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        QVERIFY(fd >= 0);
        QCOMPARE(::write(fd, data.constData(), size_t(data.size())), ssize_t(data.size()));
        ::close(fd);
    }

    static QByteArray readRaw(const QByteArray &path)
    {
        QByteArray data;
        const int fd = ::open(path.constData(), O_RDONLY);
        if (fd < 0)
            return data;
        char buffer[4096];
        for (ssize_t got; (got = ::read(fd, buffer, sizeof buffer)) > 0;)
            data.append(buffer, got);
        ::close(fd);
        return data;
    }

    // Runs a shell command line (tar with a glob) in folder.
    static void tarIn(const QString &folder, const QString &command)
    {
        QProcess process;
        process.setWorkingDirectory(folder);
        process.start(QStringLiteral("sh"), {QStringLiteral("-c"), command});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
    }

    // Calls handler on the first visible top-level widget of type T, from
    // the event loop the test is waiting in. Static dialogs
    // (QMessageBox::warning, QInputDialog::getText) block in their own
    // loop, so they are answered this way. Handlers that have not run when
    // the test ends are dropped.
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
    std::unique_ptr<QObject> m_watchers;
    std::unique_ptr<QTemporaryDir> m_settingsDir;
    std::unique_ptr<core::Settings> m_settings;
    std::unique_ptr<app::MainWindow> m_window;
    QTreeView *m_view = nullptr;
};

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
