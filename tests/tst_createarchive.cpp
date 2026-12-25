// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for creating archives from the main window, with 7-Zip
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/CreateArchiveDialog.h"
#include "app/MainWindow.h"
#include "app/TaskDialog.h"

#include "core/Location.h"
#include "core/Secret.h"
#include "core/Settings.h"
#include "core/backends/SevenZipCommand.h"
#include "core/backends/SevenZipListParser.h"
#include "core/backends/SevenZipLocator.h"
#include "pea/PeaReader.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QHash>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QUrl>
#include <QProcess>
#include <QRandomGenerator>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QMessageBox>
#include <QTest>

#include <sys/stat.h>
#include <QTreeView>

#include "WindowTestSupport.h"

using namespace ceazip;
using core::diskLocation;
using testsupport::writeFile;

namespace {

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

bool taskDialogFinished()
{
    app::TaskDialog *dialog = visibleTaskDialog();
    if (!dialog)
        return false;
    auto *buttons = dialog->findChild<QDialogButtonBox *>();
    return buttons && buttons->button(QDialogButtonBox::Close)->isEnabled();
}

void closeTaskDialog()
{
    if (app::TaskDialog *dialog = visibleTaskDialog())
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Close)->click();
}

} // namespace

class TestCreateArchive : public QObject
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
        qputenv("HOME", QFile::encodeName(m_tmp.path()));
        // ceazip-pea, built beside ceazip.
        qputenv("PATH", QByteArray(CEAZIP_PEA_DIR) + ':' + qgetenv("PATH"));
    }

    void init()
    {
        m_watchers = std::make_unique<QObject>();
        m_work = std::make_unique<QTemporaryDir>(m_tmp.filePath(QStringLiteral("work-XXXXXX")));
        QVERIFY(m_work->isValid());
        writeFile(path("notes.txt"), "notes\n");
        writeFile(path("docs/a.txt"), "a\n");
        writeFile(path("docs/sub/b.txt"), "b\n");
        m_settings = std::make_unique<core::Settings>(m_tmp.filePath(QStringLiteral("CeaZip.conf")));
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        m_window->navigate(diskLocation(m_work->path()));
        QTRY_VERIFY(names().contains(QStringLiteral("notes.txt")));
    }

    void cleanup()
    {
        testsupport::closeOtherWindows(m_window.get());
        m_window.reset();
        m_settings.reset();
        QFile::remove(m_tmp.filePath(QStringLiteral("CeaZip.conf")));
        m_work.reset();
        m_watchers.reset();
    }

    void actionNeedsASelectionOnDisk()
    {
        QAction *add = addAction();
        QVERIFY(!add->isEnabled());
        select({QStringLiteral("notes.txt")});
        QVERIFY(add->isEnabled());
        // Not inside an archive.
        createWith([](app::CreateArchiveDialog *) {});
        m_window->openArchive(path("notes.7z"));
        QTRY_COMPARE(m_window->location(), core::archiveLocation(path("notes.7z")));
        QVERIFY(!add->isEnabled());
    }

    void selectionOfAnotherFolderIsNotUsed()
    {
        select({QStringLiteral("notes.txt")});
        m_window->navigate(diskLocation(path("docs")));
        QTRY_VERIFY(names().contains(QStringLiteral("a.txt")));
        QVERIFY(!addAction()->isEnabled());
        QVERIFY(m_view->selectionModel()->selectedRows().isEmpty());
    }

    void linksAreStoredAsLinks()
    {
        QVERIFY(QFile::link(QStringLiteral(".."), path("docs/up")));
        select({QStringLiteral("docs")});
        createWith([](app::CreateArchiveDialog *) {});
        // Not followed: the archive holds the link, not the tree above it.
        const QStringList contents = list(path("docs.7z"));
        QVERIFY(contents.contains(QStringLiteral("docs/up")));
        QVERIFY(!contents.contains(QStringLiteral("docs/up/notes.txt")));
        QVERIFY(contents.size() < 10);
    }

    void createsEachType_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QStringList>("items");
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QStringList>("listed");
        QTest::newRow("7z") << "7z" << QStringList{"notes.txt", "docs"} << "%1.7z"
                            << QStringList{"notes.txt", "docs/a.txt", "docs/sub/b.txt"};
        QTest::newRow("zip") << "zip" << QStringList{"docs"} << "docs.zip"
                             << QStringList{"docs/a.txt", "docs/sub/b.txt"};
        QTest::newRow("tar") << "tar" << QStringList{"docs"} << "docs.tar"
                             << QStringList{"docs/a.txt", "docs/sub/b.txt"};
        QTest::newRow("gzip") << "gzip" << QStringList{"notes.txt"} << "notes.txt.gz"
                              << QStringList{"notes.txt"};
        QTest::newRow("bzip2") << "bzip2" << QStringList{"notes.txt"} << "notes.txt.bz2"
                               << QStringList{"notes.txt"};
        QTest::newRow("xz") << "xz" << QStringList{"notes.txt"} << "notes.txt.xz"
                            << QStringList{"notes.txt"};
        QTest::newRow("wim") << "wim" << QStringList{"docs"} << "docs.wim"
                             << QStringList{"docs/a.txt", "docs/sub/b.txt"};
    }

    void createsEachType()
    {
        QFETCH(QString, type);
        QFETCH(QStringList, items);
        QFETCH(QString, archive);
        QFETCH(QStringList, listed);
        // Several items take the name of their folder.
        archive = archive.arg(QDir(m_work->path()).dirName());
        select(items);
        createWith([&type](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(type);
        });
        QVERIFY(QFile::exists(path(archive)));
        QStringList contents = list(path(archive));
        contents.sort();
        listed.sort();
        QCOMPARE(contents, listed);
        // The new archive is selected.
        QTRY_COMPARE(currentName(), archive);
    }

    void createsStreamArchives_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QString>("item");
        QTest::newRow("zstd") << "zstd" << "notes.txt.zst" << "notes.txt";
        QTest::newRow("brotli") << "brotli" << "notes.txt.br" << "notes.txt";
        // zstd refuses links it is given.
        QTest::newRow("zstd, link") << "zstd" << "link.txt.zst" << "link.txt";
    }

    void createsStreamArchives()
    {
        QFETCH(QString, type);
        QFETCH(QString, archive);
        QFETCH(QString, item);
        const QString program = QStandardPaths::findExecutable(type);
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL(qPrintable(type + QStringLiteral(" is not installed")));
            QSKIP("not installed");
        }
        QFile::link(path("notes.txt"), path("link.txt"));
        QTRY_VERIFY(names().contains(QStringLiteral("link.txt")));
        select({item});
        createWith([&type](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(type);
        });
        QProcess process;
        process.start(program, {QStringLiteral("-d"), QStringLiteral("-c"), path(archive)});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
        QCOMPARE(process.readAllStandardOutput(), QByteArray("notes\n"));
        QTRY_COMPARE(currentName(), archive);
    }

    void createsTarBefore_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("extension");
        for (const char *type : {"7z", "zip", "gzip", "bzip2", "xz", "wim", "zstd", "brotli", "zpaq", "pea"}) {
            const QHash<QString, QString> special{
                {"gzip", "gz"}, {"bzip2", "bz2"}, {"zstd", "zst"}, {"brotli", "br"}};
            QTest::newRow(type) << type << special.value(QLatin1String(type), QLatin1String(type));
        }
    }

    void createsTarBefore()
    {
        QFETCH(QString, type);
        QFETCH(QString, extension);
        if (QStringList{"zstd", "brotli", "zpaq"}.contains(type) && QStandardPaths::findExecutable(type).isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL(qPrintable(type + QStringLiteral(" is not installed")));
            QSKIP("not installed");
        }
        // Encrypted where it can be: the tar is not, the archive is.
        const bool encrypt = type == QStringLiteral("7z");
        select({QStringLiteral("docs")});
        createWith([&](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(type);
            dialog->findChild<QCheckBox *>(QStringLiteral("tarBefore"))->setChecked(true);
            dialog->findChild<QCheckBox *>(QStringLiteral("longWindow"))->setChecked(true);
            if (encrypt) {
                dialog->findChild<QLineEdit *>(QStringLiteral("password"))->setText(QStringLiteral("pw"));
                dialog->findChild<QLineEdit *>(QStringLiteral("confirmPassword"))->setText(QStringLiteral("pw"));
            }
        });
        const QString archive = QStringLiteral("docs.tar.") + extension;
        QVERIFY(QFile::exists(path(archive)));
        QTRY_COMPARE(currentName(), archive);
        // Nothing is left of the tar.
        QStringList left = QDir(m_work->path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        QCOMPARE(left, (QStringList{"docs", archive, "notes.txt"}));
        if (encrypt) {
            QVERIFY(test(path(archive), QStringLiteral("pw")));
            QVERIFY(!test(path(archive), QStringLiteral("no")));
            return;
        }
        if (type == QStringLiteral("zpaq") || type == QStringLiteral("pea"))
            return;
        // Extracted by CeaZip, it gives the files back.
        QVERIFY(QDir(path("docs")).removeRecursively());
        m_window->openArchive(path(archive));
        QTRY_COMPARE(m_window->location(), core::archiveLocation(path(archive)));
        QTRY_COMPARE(names(), QStringList{QStringLiteral("docs.tar")});
        m_window->extractArchive(m_work->path(), false);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(path("docs/sub/b.txt")) && taskDialogFinished(), 30000);
        closeTaskDialog();
        QVERIFY(!QFile::exists(path("docs/docs.tar")));
    }

    void stoppedTarBeforeLeavesNothing()
    {
        QFile big(path("docs/big.bin"));
        QVERIFY(big.open(QIODevice::WriteOnly));
        QVERIFY(big.resize(qint64(20) << 30)); // Sparse: slow to tar, no space taken.
        big.close();
        select({QStringLiteral("docs")});
        testsupport::whenShown<app::CreateArchiveDialog>(m_watchers.get(), [](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("gzip"));
            dialog->accept();
        });
        addAction()->trigger();
        QTRY_VERIFY(visibleTaskDialog());
        QVERIFY(!taskDialogFinished());
        for (QPushButton *button : visibleTaskDialog()->findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("Stop"))
                button->click();
        }
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QCOMPARE(QDir(m_work->path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                 (QStringList{"docs", "notes.txt"}));
    }

    void createsZpaqArchives()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("zpaq"));
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("zpaq is not installed");
            QSKIP("zpaq is not installed");
        }
        QFile::link(path("notes.txt"), path("link.txt"));
        QTRY_VERIFY(names().contains(QStringLiteral("link.txt")));
        select({QStringLiteral("docs"), QStringLiteral("link.txt")});
        createWith([](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("zpaq"));
        });
        const QString archive = QDir(m_work->path()).dirName() + QStringLiteral(".zpaq");
        QProcess process;
        process.start(program, {QStringLiteral("l"), path(archive)});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
        // Each item under its own name, not its absolute path; the link
        // as the file it names.
        QStringList stored;
        for (const QByteArray &line : process.readAllStandardOutput().split('\n')) {
            if (line.startsWith("- "))
                stored << QString::fromUtf8(line.mid(line.lastIndexOf(' ') + 1));
        }
        stored.sort();
        QCOMPARE(stored, (QStringList{"docs/", "docs/a.txt", "docs/sub/", "docs/sub/b.txt",
                                      "link.txt"}));
        QTRY_COMPARE(currentName(), archive);
    }

    // Review finding: zpaq's warning (1: a file it could not read) was
    // taken for a failure, and the archive of everything else removed.
    void zpaqWarningsKeepTheArchive()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("zpaq")).isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("zpaq is not installed");
            QSKIP("zpaq is not installed");
        }
        writeFile(path("docs/locked.txt"), "secret");
        QVERIFY(QFile::setPermissions(path("docs/locked.txt"), QFileDevice::Permissions()));
        if (QFile(path("docs/locked.txt")).open(QIODevice::ReadOnly))
            QSKIP("Running with rights that read any file");
        select({QStringLiteral("docs")});
        bool shown = false;
        testsupport::whenShown<app::CreateArchiveDialog>(m_watchers.get(), [&shown](app::CreateArchiveDialog *dialog) {
            shown = true;
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("zpaq"));
            dialog->accept();
        });
        addAction()->trigger();
        QTRY_VERIFY(shown);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        QVERIFY(QFile::setPermissions(path("docs/locked.txt"), QFile::ReadOwner | QFile::WriteOwner));
        QVERIFY(QFile::exists(path("docs.zpaq")));
    }

    // Review finding: 7-Zip waits forever on a pipe it adds to a zip or a
    // tar (a single-file type on one given itself): said before, not hung.
    void pipesAreRefused()
    {
        const QString pipe = path("docs/pipe");
        QCOMPARE(::mkfifo(QFile::encodeName(pipe).constData(), 0600), 0);
        select({QStringLiteral("docs")});
        testsupport::whenShown<app::CreateArchiveDialog>(m_watchers.get(), [](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("zip"));
            dialog->accept();
        });
        QString shown;
        testsupport::whenShown<QMessageBox>(m_watchers.get(), [&shown](QMessageBox *box) {
            shown = box->text() + box->informativeText();
            box->accept();
        });
        addAction()->trigger();
        QTRY_VERIFY(!shown.isEmpty());
        QVERIFY2(shown.contains(pipe), qPrintable(shown));
        QVERIFY(!visibleTaskDialog());
        QVERIFY(!QFile::exists(path("docs.zip")));
        QVERIFY(QFile::remove(pipe));
    }

    void packsExecutablesWithUpx()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("upx"));
        if (program.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("upx is not installed");
            QSKIP("upx is not installed");
        }
        QVERIFY(QFile::copy(QStringLiteral("/usr/bin/cat"), path("prog")));
        QTRY_VERIFY(names().contains(QStringLiteral("prog")));
        select({QStringLiteral("prog")});
        createWith([](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("upx"));
            dialog->findChild<QComboBox *>(QStringLiteral("level"))->setCurrentText(QStringLiteral("Fastest"));
        });
        // A packed copy that still runs; the program itself is kept.
        const QString packed = path("prog - 1");
        QVERIFY(QFile::exists(packed));
        QProcess process;
        process.start(packed, {path("notes.txt")});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.readAllStandardOutput(), QByteArray("notes\n"));
        QProcess test;
        test.start(program, {QStringLiteral("-t"), packed});
        QVERIFY(test.waitForFinished(30000));
        QCOMPARE(test.exitCode(), 0);
        QTRY_COMPARE(currentName(), QStringLiteral("prog - 1"));
    }

    void droppedFilesAreAdded()
    {
        // From elsewhere, while an archive is shown: a new archive of them.
        const QString other = m_work->filePath(QStringLiteral("docs/sub"));
        QStringList offered;
        testsupport::whenShown<app::CreateArchiveDialog>(
            m_watchers.get(), [&offered](app::CreateArchiveDialog *dialog) {
                offered = dialog->inputs();
                dialog->reject();
            });
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(path("notes.txt")), QUrl::fromLocalFile(other)});
        const QPoint at = m_view->viewport()->mapTo(m_window.get(), m_view->viewport()->rect().center());
        // Qt 6.4 has only the QPoint constructor, deprecated later.
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        QDragEnterEvent enter(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QT_WARNING_POP
        QApplication::sendEvent(m_window.get(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent dropped(QPointF(at), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(m_window.get(), &dropped);
        QTRY_COMPARE(offered, (QStringList{path("notes.txt"), other}));
    }

    // Review finding: inputs too many for the command line go in a list
    // file, from which 7-Zip trims spaces, tabs and quotes: a name ending
    // in a space would be another. 7z and PEA archives made through a list
    // hold every input; a name 7-Zip's list would change is refused.
    void manyInputsGoThroughAListFile()
    {
        // Over 1 MiB of paths: 320 files in folders with long names.
        QString deep = m_work->path();
        for (int i = 0; i < 15; ++i)
            deep += QLatin1Char('/') + QString(240, QLatin1Char(char('a' + i)));
        QVERIFY(QDir().mkpath(deep));
        QStringList inputs;
        for (int i = 0; i < 320; ++i) {
            inputs << deep + QStringLiteral("/f%1").arg(i);
            writeFile(inputs.last(), QByteArray::number(i));
        }
        const QString spaced = deep + QStringLiteral("/ends with space ");
        writeFile(spaced, "space\n");
        auto create = [this](const QStringList &files, const QString &type, QString *warned) {
            testsupport::whenShown<app::CreateArchiveDialog>(m_watchers.get(), [type](app::CreateArchiveDialog *dialog) {
                dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(type);
                dialog->accept();
            });
            testsupport::whenShown<QMessageBox>(m_watchers.get(), [warned](QMessageBox *box) {
                *warned = box->text();
                box->accept();
            });
            dropFiles(files);
            QTRY_VERIFY_WITH_TIMEOUT(!warned->isEmpty() || taskDialogFinished(), 60000);
            if (!visibleTaskDialog())
                return;
            QStringList texts;
            for (const QLabel *label : visibleTaskDialog()->findChildren<QLabel *>())
                texts << label->text();
            closeTaskDialog();
            QVERIFY2(texts.join(QLatin1Char('\n')).contains(QStringLiteral("successfully")),
                     qPrintable(texts.join(QLatin1Char('\n'))));
        };
        const QString archive = deep + QLatin1Char('/') + QString(240, QLatin1Char('o'));
        QString warned;
        create(inputs + QStringList{spaced}, QStringLiteral("7z"), &warned);
        QVERIFY2(warned.contains(QStringLiteral("ends with space ")), qPrintable(warned));
        QVERIFY(!QFileInfo::exists(archive + QStringLiteral(".7z")));

        warned.clear();
        create(inputs, QStringLiteral("7z"), &warned);
        QVERIFY2(warned.isEmpty(), qPrintable(warned));
        QStringList contents = list(archive + QStringLiteral(".7z"));
        QCOMPARE(contents.size(), 320);
        QVERIFY(contents.contains(QStringLiteral("f319")));

        // ceazip-pea's list keeps the space.
        create(inputs + QStringList{spaced}, QStringLiteral("pea"), &warned);
        QVERIFY2(warned.isEmpty(), qPrintable(warned));
        pea::PeaOptions options;
        options.mode = pea::PeaMode::Test;
        const pea::PeaResult result = pea::readPea(archive + QStringLiteral(".pea"), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QStringList stored;
        for (const pea::PeaEntry &entry : result.entries)
            stored << entry.path;
        QCOMPARE(stored.size(), 321);
        QVERIFY(stored.contains(QStringLiteral("ends with space ")));
    }

    void stoppedStreamLeavesNothing()
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("zstd"));
        if (program.isEmpty())
            QSKIP("zstd is not installed");
        // Long enough to stop: random data at zstd's slowest level.
        QFile big(path("big.bin"));
        QVERIFY(big.open(QIODevice::WriteOnly));
        QByteArray block(1 << 20, Qt::Uninitialized);
        for (int i = 0; i < 64; ++i) {
            for (char &c : block)
                c = char(QRandomGenerator::global()->generate());
            big.write(block);
        }
        big.close();
        QTRY_VERIFY(names().contains(QStringLiteral("big.bin")));
        select({QStringLiteral("big.bin")});
        bool shown = false;
        testsupport::whenShown<app::CreateArchiveDialog>(
            m_watchers.get(), [&](app::CreateArchiveDialog *dialog) {
                shown = true;
                dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("zstd"));
                dialog->findChild<QComboBox *>(QStringLiteral("level"))->setCurrentText(QStringLiteral("Ultra"));
                dialog->accept();
            });
        addAction()->trigger();
        QTRY_VERIFY(shown);
        QTRY_VERIFY(visibleTaskDialog());
        QTRY_VERIFY(QFile::exists(path("big.bin.zst")));
        QVERIFY(!taskDialogFinished());
        for (QPushButton *button : visibleTaskDialog()->findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("Stop"))
                button->click();
        }
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        closeTaskDialog();
        // No cut-off archive that looks whole.
        QTRY_VERIFY(!QFile::exists(path("big.bin.zst")));
    }

    void createsPeaArchives_data()
    {
        QTest::addColumn<QString>("password");
        QTest::addColumn<QString>("split");
        QTest::newRow("plain") << QString() << QString();
        QTest::newRow("encrypted") << QStringLiteral("pw") << QString();
        QTest::newRow("volumes") << QString() << QStringLiteral("Floppy 1.44 MB");
    }

    void createsPeaArchives()
    {
        // Written by ceazip-pea, read back by CeaZip.
        QFETCH(QString, password);
        QFETCH(QString, split);
        select({QStringLiteral("docs"), QStringLiteral("notes.txt")});
        createWith([&password, &split](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("pea"));
            dialog->findChild<QLineEdit *>(QStringLiteral("password"))->setText(password);
            dialog->findChild<QLineEdit *>(QStringLiteral("confirmPassword"))->setText(password);
            if (!split.isEmpty())
                dialog->findChild<QComboBox *>(QStringLiteral("split"))->setCurrentText(split);
        });
        const QString archive = QDir(m_work->path()).dirName()
            + (split.isEmpty() ? QStringLiteral(".pea") : QStringLiteral(".000001.pea"));
        QVERIFY(QFile::exists(path(archive)));
        pea::PeaOptions options;
        options.mode = pea::PeaMode::Test;
        options.password = password.toUtf8();
        const pea::PeaResult result = pea::readPea(path(archive), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.info.encrypted, !password.isEmpty());
        QStringList stored;
        for (const pea::PeaEntry &entry : result.entries)
            stored << entry.path + (entry.folder ? QStringLiteral("/") : QString());
        stored.sort();
        QCOMPARE(stored, (QStringList{"docs/", "docs/a.txt", "docs/sub/", "docs/sub/b.txt", "notes.txt"}));
        QTRY_COMPARE(currentName(), archive);
    }

    // Options > Filters: exclusions leave matching files out, in
    // subfolders too.
    void filtersLeaveFilesOut()
    {
        core::Filters filters;
        filters.enabled = true;
        filters.exclude = {QStringLiteral("b.txt")};
        m_settings->setFilters(filters);
        select({QStringLiteral("docs")});
        createWith([](app::CreateArchiveDialog *) {});
        const QStringList stored = list(path("docs.7z"), QString());
        QVERIFY2(stored.contains(QStringLiteral("docs/a.txt")), qPrintable(stored.join(QLatin1Char(','))));
        QVERIFY(!stored.contains(QStringLiteral("docs/sub/b.txt")));
        m_settings->setFilters(core::Filters{});
    }

    void encryptsWithPassword()
    {
        select({QStringLiteral("docs")});
        createWith([](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QLineEdit *>(QStringLiteral("password"))->setText(QStringLiteral("pw"));
            dialog->findChild<QLineEdit *>(QStringLiteral("confirmPassword"))
                ->setText(QStringLiteral("pw"));
            dialog->findChild<QCheckBox *>(QStringLiteral("encryptNames"))->setChecked(true);
        });
        // Names are hidden without the password, and readable with it.
        QVERIFY(list(path("docs.7z"), QStringLiteral("wrong")).isEmpty());
        QVERIFY(list(path("docs.7z"), QStringLiteral("pw")).contains(QStringLiteral("docs/a.txt")));
        QVERIFY(test(path("docs.7z"), QStringLiteral("pw")));
        QVERIFY(!test(path("docs.7z"), QStringLiteral("wrong")));
    }

    void encryptsWithKeyfile()
    {
        select({QStringLiteral("docs")});
        const QString key = path("notes.txt");
        createWith([&key](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QLineEdit *>(QStringLiteral("password"))->setText(QStringLiteral("pw"));
            dialog->findChild<QLineEdit *>(QStringLiteral("confirmPassword"))
                ->setText(QStringLiteral("pw"));
            dialog->findChild<QLineEdit *>(QStringLiteral("keyfile"))->setText(key);
        });
        // As PeaZip: the keyfile's hash, then the password.
        QVERIFY(test(path("docs.7z"), *core::keyfileHash(key) + QStringLiteral("pw")));
        QVERIFY(!test(path("docs.7z"), QStringLiteral("pw")));
    }

    void encryptsPeaWithKeyfile()
    {
        select({QStringLiteral("docs")});
        // Review finding: PeaZip cannot open a cascade with this much key
        // material (over 128 bytes); EAX256 then, which it can.
        const QString key = path("key.bin");
        writeFile(key, QByteArray(300, 'k'));
        createWith([&key](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("pea"));
            dialog->findChild<QLineEdit *>(QStringLiteral("password"))->setText(QStringLiteral("pw"));
            dialog->findChild<QLineEdit *>(QStringLiteral("confirmPassword"))
                ->setText(QStringLiteral("pw"));
            dialog->findChild<QLineEdit *>(QStringLiteral("keyfile"))->setText(key);
        });
        pea::PeaOptions options;
        options.mode = pea::PeaMode::Test;
        options.password = "pw";
        QVERIFY(pea::readPea(path("docs.pea"), options).wrongPassword);
        options.keyfile = key;
        const pea::PeaResult result = pea::readPea(path("docs.pea"), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.info.encryption, QStringLiteral("EAX256"));
    }

    void zipPasswordUsesZipCryptoUnlessAsked()
    {
        select({QStringLiteral("docs")});
        createWith([](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("zip"));
            dialog->findChild<QLineEdit *>(QStringLiteral("password"))->setText(QStringLiteral("pw"));
            dialog->findChild<QLineEdit *>(QStringLiteral("confirmPassword"))
                ->setText(QStringLiteral("pw"));
        });
        QVERIFY(test(path("docs.zip"), QStringLiteral("pw")));
        QVERIFY(!test(path("docs.zip"), QStringLiteral("wrong")));
        QVERIFY(technicalListing(path("docs.zip"), QStringLiteral("pw")).contains(QStringLiteral("ZipCrypto")));
    }

    void zipPasswordUsesAesWhenAsked()
    {
        select({QStringLiteral("docs")});
        createWith([](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("type"))->setCurrentText(QStringLiteral("zip"));
            dialog->findChild<QLineEdit *>(QStringLiteral("password"))->setText(QStringLiteral("pw"));
            dialog->findChild<QLineEdit *>(QStringLiteral("confirmPassword"))
                ->setText(QStringLiteral("pw"));
            dialog->findChild<QCheckBox *>(QStringLiteral("zipAes"))->setChecked(true);
        });
        QVERIFY(test(path("docs.zip"), QStringLiteral("pw")));
        QVERIFY(technicalListing(path("docs.zip"), QStringLiteral("pw")).contains(QStringLiteral("AES-256")));
    }

    void splitsIntoVolumes()
    {
        QByteArray noise;
        for (int i = 0; i < 6000; ++i)
            noise.append(char((i * 7919) % 251));
        writeFile(path("noise.bin"), noise);
        QTRY_VERIFY(names().contains(QStringLiteral("noise.bin")));
        select({QStringLiteral("noise.bin")});
        createWith([](app::CreateArchiveDialog *dialog) {
            dialog->findChild<QComboBox *>(QStringLiteral("level"))->setCurrentText(QStringLiteral("Store"));
            dialog->findChild<QComboBox *>(QStringLiteral("split"))->setCurrentIndex(1);
            dialog->findChild<QSpinBox *>(QStringLiteral("volumeSize"))->setValue(2);
            dialog->findChild<QComboBox *>(QStringLiteral("volumeUnit"))->setCurrentText(QStringLiteral("KB"));
        });
        QVERIFY(QFile::exists(path("noise.7z.001")));
        QVERIFY(QFile::exists(path("noise.7z.003")));
        QVERIFY(list(path("noise.7z.001")).contains(QStringLiteral("noise.bin")));
        QTRY_COMPARE(currentName(), QStringLiteral("noise.7z.001"));
    }

    void existingArchiveGetsANewName()
    {
        writeFile(path("notes.7z"), "not to be touched\n");
        QTRY_VERIFY(names().contains(QStringLiteral("notes.7z")));
        select({QStringLiteral("notes.txt")});
        createWith([](app::CreateArchiveDialog *) {});
        QCOMPARE(QFile(path("notes.7z")).size(), qint64(18));
        QVERIFY(list(path("notes - 1.7z")).contains(QStringLiteral("notes.txt")));
    }

private:
    QString path(const QString &name) const { return m_work->filePath(name); }

    QAction *addAction() const
    {
        auto *action = m_window->findChild<QAction *>(QStringLiteral("addToArchive"));
        if (!action)
            qFatal("no addToArchive action");
        return action;
    }

    QStringList names() const
    {
        QStringList result;
        const QAbstractItemModel *model = m_view->model();
        const QModelIndex root = m_view->rootIndex();
        for (int row = 0; row < model->rowCount(root); ++row)
            result << model->index(row, 0, root).data().toString();
        return result;
    }

    QString currentName() const { return m_view->currentIndex().siblingAtColumn(0).data().toString(); }

    void select(const QStringList &wanted)
    {
        QTRY_VERIFY(names().contains(wanted.first()));
        m_view->selectionModel()->clearSelection();
        const QAbstractItemModel *model = m_view->model();
        const QModelIndex root = m_view->rootIndex();
        for (int row = 0; row < model->rowCount(root); ++row) {
            const QModelIndex index = model->index(row, 0, root);
            if (wanted.contains(index.data().toString()))
                m_view->selectionModel()->select(
                    index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        QCOMPARE(m_view->selectionModel()->selectedRows().size(), wanted.size());
    }

    // Drops files on the window, as from a file manager.
    void dropFiles(const QStringList &files)
    {
        QMimeData data;
        QList<QUrl> urls;
        for (const QString &file : files)
            urls << QUrl::fromLocalFile(file);
        data.setUrls(urls);
        const QPoint at = m_view->viewport()->mapTo(m_window.get(), m_view->viewport()->rect().center());
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        QDragEnterEvent enter(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QT_WARNING_POP
        QApplication::sendEvent(m_window.get(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent dropped(QPointF(at), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(m_window.get(), &dropped);
    }

    // Opens the dialog, lets set() choose, creates, and waits for the task.
    void createWith(const std::function<void(app::CreateArchiveDialog *)> &set)
    {
        bool shown = false;
        testsupport::whenShown<app::CreateArchiveDialog>(
            m_watchers.get(), [&](app::CreateArchiveDialog *dialog) {
                shown = true;
                set(dialog);
                dialog->accept();
            });
        addAction()->trigger();
        QTRY_VERIFY(shown);
        QTRY_VERIFY_WITH_TIMEOUT(taskDialogFinished(), 30000);
        QStringList texts;
        for (const QLabel *label : visibleTaskDialog()->findChildren<QLabel *>())
            texts << label->text();
        closeTaskDialog();
        // Warnings count too: the task must have ended well.
        QVERIFY2(texts.join(QLatin1Char('\n')).contains(QStringLiteral("successfully")),
                 qPrintable(texts.join(QLatin1Char('\n'))));
    }

    QString run(const QStringList &arguments) const
    {
        QProcess process;
        process.start(m_sevenZip, arguments);
        if (!process.waitForFinished(30000))
            return QString();
        return QString::fromUtf8(process.readAllStandardOutput());
    }

    // Files in archive, as CeaZip reads 7-Zip's listing (empty when it
    // cannot).
    QStringList list(const QString &archive, const QString &password = QStringLiteral("x")) const
    {
        QProcess process;
        process.start(m_sevenZip, core::sevenZipListArguments(archive));
        process.write(core::sevenZipPasswordInput(password));
        process.closeWriteChannel();
        if (!process.waitForFinished(30000))
            return {};
        const core::ArchiveListing listing =
            core::sevenZipListingFromRun(QString::fromUtf8(process.readAllStandardOutput()),
                                         QString::fromUtf8(process.readAllStandardError()));
        QStringList paths;
        if (!listing.valid || listing.needsPassword)
            return paths;
        for (const core::ArchiveEntry &entry : listing.entries) {
            if (!entry.isFolder)
                paths << entry.path;
        }
        return paths;
    }

    QString technicalListing(const QString &archive, const QString &password) const
    {
        return run({QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("-p") + password, archive});
    }

    bool test(const QString &archive, const QString &password) const
    {
        QProcess process;
        process.start(m_sevenZip, {QStringLiteral("t"), QStringLiteral("-p") + password, archive});
        return process.waitForFinished(30000) && process.exitStatus() == QProcess::NormalExit
            && process.exitCode() == 0;
    }

    QString m_sevenZip;
    QTemporaryDir m_tmp;
    std::unique_ptr<QTemporaryDir> m_work;
    std::unique_ptr<QObject> m_watchers;
    std::unique_ptr<core::Settings> m_settings;
    std::unique_ptr<app::MainWindow> m_window;
    QTreeView *m_view = nullptr;
};

QTEST_MAIN(TestCreateArchive)
#include "tst_createarchive.moc"
