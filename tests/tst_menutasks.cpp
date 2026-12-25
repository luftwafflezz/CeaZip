// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for what the file managers' menus ask of CeaZip
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/CreateArchiveDialog.h"
#include "app/MainWindow.h"
#include "app/MenuTasks.h"
#include "app/PasswordDialog.h"
#include "app/TaskDialog.h"

#include "core/Settings.h"
#include "core/backends/SevenZipLocator.h"

#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

#include "WindowTestSupport.h"

using namespace ceazip;
using testsupport::readFile;
using testsupport::whenShown;
using testsupport::writeFile;

class TestMenuTasks : public QObject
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
        qputenv("PATH", QByteArray(CEAZIP_PEA_DIR) + ':' + qgetenv("PATH"));
    }

    // A home of its own for each test: its trash and settings too.
    void init()
    {
        m_tmp = std::make_unique<QTemporaryDir>();
        QVERIFY(m_tmp->isValid());
        qputenv("HOME", QFile::encodeName(m_tmp->path()));
        qputenv("XDG_DATA_HOME", QFile::encodeName(path("data")));
        QVERIFY(QDir().mkpath(path("data")));
        m_settings = std::make_unique<core::Settings>(path("CeaZip.conf"));
        writeFile(path("src/one.txt"), "one\n");
        writeFile(path("src/two.txt"), "two\n");
    }

    void cleanup()
    {
        testsupport::closeOtherWindows(nullptr);
        m_owner = std::make_unique<QObject>();
    }

    void extracts()
    {
        sevenZip({"a", path("a.7z"), path("src/one.txt"), path("src/two.txt")});
        sevenZip({"a", path("b.zip"), path("src/one.txt")});
        extract({"a.7z", "b.zip"}, false);
        QCOMPARE(readFile(path("a/one.txt")), QByteArray("one\n"));
        QCOMPARE(readFile(path("a/two.txt")), QByteArray("two\n"));
        QCOMPARE(readFile(path("b/one.txt")), QByteArray("one\n"));
        QVERIFY(QFile::exists(path("a.7z")) && QFile::exists(path("b.zip")));
        QVERIFY(trashed().isEmpty());
        // Not the user's own browsing.
        QVERIFY(m_settings->recentArchives().isEmpty());
        QVERIFY(m_settings->recentFolders().isEmpty());
    }

    // What is there already is neither merged with nor skipped: a skipped
    // file would be lost with its archive.
    void newFolderEachTime()
    {
        sevenZip({"a", path("v1.2.7z"), path("src/one.txt")});
        writeFile(path("v1.2/one.txt"), "mine\n");
        extract({"v1.2.7z"}, true);
        QCOMPARE(readFile(path("v1.2/one.txt")), QByteArray("mine\n"));
        QCOMPARE(readFile(path("v1.2_1/one.txt")), QByteArray("one\n"));
        QCOMPARE(trashed(), QStringList{"v1.2.7z"});
    }

    void trashes()
    {
        sevenZip({"a", path("a.7z"), path("src/one.txt")});
        extract({"a.7z"}, true);
        QCOMPARE(readFile(path("a/one.txt")), QByteArray("one\n"));
        QVERIFY(!QFile::exists(path("a.7z")));
        QCOMPARE(trashed(), QStringList{"a.7z"});
    }

    // A new home, without ~/.local/share: Qt alone would put the archive in
    // "files" under the folder CeaZip was started from.
    void trashesInNewHome()
    {
        sevenZip({"a", path("a.7z"), path("src/one.txt")});
        QVERIFY(QDir().rmdir(path("data")));
        extract({"a.7z"}, true);
        QCOMPARE(trashed(), QStringList{"a.7z"});
    }

    void noTrash()
    {
        sevenZip({"a", path("a.7z"), path("src/one.txt")});
        QVERIFY(QDir().rmdir(path("data")));
        writeFile(path("data"), "in the way\n");
        QString said;
        whenShown<QMessageBox>(m_owner.get(), [&said](QMessageBox *box) {
            said = box->text();
            box->accept();
        });
        extract({"a.7z"}, true);
        QVERIFY(said.contains("a.7z"));
        QVERIFY(QFile::exists(path("a.7z")));
        QCOMPARE(readFile(path("a/one.txt")), QByteArray("one\n"));
    }

    // Two steps, the tar's own second.
    void trashesTarball()
    {
        sevenZip({"a", path("p.tar"), path("src")});
        sevenZip({"a", path("p.tar.gz"), path("p.tar")});
        QVERIFY(QFile::remove(path("p.tar")));
        extract({"p.tar.gz"}, true);
        // "src" alone in "p", but there is a "src" here already.
        QCOMPARE(readFile(path("p/src/one.txt")), QByteArray("one\n"));
        QVERIFY(!QFile::exists(path("p/p.tar")));
        QCOMPARE(trashed(), QStringList{"p.tar.gz"});
    }

    // The outer file is whole, the tar in it cut off.
    void keepsTarballWithBrokenTar()
    {
        writeFile(path("src/big.bin"), QByteArray(200000, 'x'));
        sevenZip({"a", path("p.tar"), path("src")});
        QVERIFY(QFile::resize(path("p.tar"), 100000));
        sevenZip({"a", path("p.tar.gz"), path("p.tar")});
        QVERIFY(QFile::remove(path("p.tar")));
        closeFailedTask();
        extract({"p.tar.gz"}, true);
        QVERIFY(QFile::exists(path("p.tar.gz")));
        QVERIFY(trashed().isEmpty());
    }

    void trashesAllVolumes()
    {
        QByteArray noise;
        for (int n = 0; n < 60000; ++n)
            noise += char((n * 7919) >> (n % 9));
        writeFile(path("src/noise"), noise);
        sevenZip({"a", "-v20k", "-mx0", path("s.7z"), path("src/noise")});
        const QStringList volumes = QDir(m_tmp->path()).entryList({"s.7z.*"}, QDir::Files, QDir::Name);
        QVERIFY(volumes.size() > 2);
        // All selected, as a user would: one archive.
        extract(volumes, true);
        QCOMPARE(readFile(path("s/noise")), noise);
        QVERIFY(!QFile::exists(path("s_1")));
        QCOMPARE(trashed(), volumes);
    }

    // Damaged: kept, its window left to be read, and the next one done.
    void keepsDamaged()
    {
        sevenZip({"a", "-mx0", path("bad.7z"), path("src/one.txt")});
        sevenZip({"a", path("good.7z"), path("src/two.txt")});
        QByteArray bytes = readFile(path("bad.7z"));
        const qsizetype at = bytes.indexOf("one\n");
        QVERIFY(at > 0);
        bytes[at] = 'X';
        writeFile(path("bad.7z"), bytes);
        closeFailedTask();
        extract({"bad.7z", "good.7z"}, true);
        QVERIFY(m_failureSeen);
        QVERIFY(QFile::exists(path("bad.7z")));
        QCOMPARE(readFile(path("good/two.txt")), QByteArray("two\n"));
        QCOMPARE(trashed(), QStringList{"good.7z"});
    }

    void notAnArchive()
    {
        writeFile(path("no.zip"), "not a zip\n");
        sevenZip({"a", path("good.7z"), path("src/two.txt")});
        whenShown<QMessageBox>(m_owner.get(), [](QMessageBox *box) { box->accept(); });
        extract({"no.zip", "good.7z"}, true);
        QVERIFY(QFile::exists(path("no.zip")));
        QCOMPARE(trashed(), QStringList{"good.7z"});
    }

    void passwordCancelled()
    {
        sevenZip({"a", "-psecret", path("locked.7z"), path("src/one.txt")});
        whenShown<app::PasswordDialog>(m_owner.get(), [](app::PasswordDialog *dialog) { dialog->reject(); });
        extract({"locked.7z"}, true);
        QVERIFY(QFile::exists(path("locked.7z")));
        QVERIFY(!QFile::exists(path("locked")));
        QVERIFY(trashed().isEmpty());
    }

    // The filters leave files out: the archive is not all extracted.
    void keepsFiltered()
    {
        sevenZip({"a", path("a.7z"), path("src/one.txt"), path("src/two.txt")});
        core::Filters filters;
        filters.enabled = true;
        filters.exclude = QStringList{"two*"};
        m_settings->setFilters(filters);
        QString said;
        whenShown<QMessageBox>(m_owner.get(), [&said](QMessageBox *box) {
            said = box->text();
            box->accept();
        });
        extract({"a.7z"}, true);
        QVERIFY(said.contains("a.7z"));
        QVERIFY(QFile::exists(path("a/one.txt")));
        QVERIFY(QFile::exists(path("a.7z")));
        QVERIFY(trashed().isEmpty());
    }

    // The other backends tell of their end too.
    void otherBackends_data()
    {
        QTest::addColumn<QString>("program");
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QStringList>("arguments");
        QTest::newRow("zstd") << "zstd" << "one.txt.zst" << QStringList{"-q", "src/one.txt", "-o", "one.txt.zst"};
        QTest::newRow("brotli") << "brotli" << "one.txt.br" << QStringList{"src/one.txt", "-o", "one.txt.br"};
        QTest::newRow("zpaq") << "zpaq" << "one.zpaq" << QStringList{"a", "one.zpaq", "src/one.txt"};
        QTest::newRow("pea") << "" << "one.pea" << QStringList{};
    }

    void otherBackends()
    {
        QFETCH(QString, program);
        QFETCH(QString, archive);
        QFETCH(QStringList, arguments);
        if (program.isEmpty()) {
            QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/pea/store.pea"), path(archive)));
        } else {
            if (QStandardPaths::findExecutable(program).isEmpty())
                QSKIP(qPrintable(program + " is not installed"));
            QProcess process;
            process.setWorkingDirectory(m_tmp->path());
            process.start(program, arguments);
            QVERIFY(process.waitForFinished());
            QCOMPARE(process.exitCode(), 0);
        }
        extract({archive}, true);
        QCOMPARE(trashed(), QStringList{archive});
    }

    void adds()
    {
        whenShown<app::CreateArchiveDialog>(m_owner.get(), [this](app::CreateArchiveDialog *dialog) {
            QCOMPARE(dialog->inputs(), (QStringList{path("src/one.txt"), path("src/two.txt")}));
            dialog->accept();
        });
        run([this](app::MenuTasks &tasks) { tasks.add({path("src/one.txt"), path("src/two.txt")}); });
        QCOMPARE(QDir(path("src")).entryList(QDir::Files).size(), 3);
    }

    void addCancelled()
    {
        whenShown<app::CreateArchiveDialog>(m_owner.get(), [](app::CreateArchiveDialog *dialog) { dialog->reject(); });
        run([this](app::MenuTasks &tasks) { tasks.add({path("src/one.txt")}); });
        QCOMPARE(QDir(path("src")).entryList(QDir::Files).size(), 2);
    }

private:
    QString path(const QString &name) const { return m_tmp->filePath(name); }

    void sevenZip(const QStringList &arguments)
    {
        QProcess process;
        process.start(m_sevenZip, arguments);
        QVERIFY(process.waitForFinished());
        QVERIFY2(process.exitCode() == 0, process.readAllStandardOutput().constData());
    }

    // To the end, with nothing left on screen.
    void run(const std::function<void(app::MenuTasks &)> &start)
    {
        app::MainWindow window(*m_settings, nullptr, app::MainWindow::Purpose::MenuTask);
        app::MenuTasks tasks(window, *m_settings);
        QSignalSpy finished(&tasks, &app::MenuTasks::finished);
        start(tasks);
        QVERIFY(finished.wait(30000));
        QVERIFY(!window.isVisible());
        const QWidgetList widgets = QApplication::topLevelWidgets();
        for (const QWidget *widget : widgets)
            QVERIFY2(!widget->isVisible(), widget->metaObject()->className());
    }

    void extract(const QStringList &names, bool trash)
    {
        QStringList paths;
        for (const QString &name : names)
            paths << path(name);
        run([&](app::MenuTasks &tasks) { tasks.extract(paths, trash); });
    }

    // Closes a task's window once it has failed (it stays until then).
    void closeFailedTask()
    {
        m_failureSeen = false;
        auto *timer = new QTimer(m_owner.get());
        connect(timer, &QTimer::timeout, timer, [this, timer]() {
            const QWidgetList widgets = QApplication::topLevelWidgets();
            for (QWidget *widget : widgets) {
                auto *dialog = qobject_cast<app::TaskDialog *>(widget);
                if (!dialog || !dialog->isVisible())
                    continue;
                // Still there a while after its end.
                auto *runner = dialog->findChild<launcher::TaskRunner *>();
                if (runner && !runner->isRunning() && ++m_ended > 5) {
                    m_failureSeen = true;
                    timer->stop();
                    dialog->close();
                    return;
                }
            }
        });
        m_ended = 0;
        timer->start(30);
    }

    QStringList trashed() const
    {
        return QDir(path("data/Trash/files")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name);
    }

    QString m_sevenZip;
    std::unique_ptr<QTemporaryDir> m_tmp;
    std::unique_ptr<core::Settings> m_settings;
    std::unique_ptr<QObject> m_owner = std::make_unique<QObject>();
    bool m_failureSeen = false;
    int m_ended = 0;
};

QTEST_MAIN(TestMenuTasks)
#include "tst_menutasks.moc"
