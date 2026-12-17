// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the window's file tools (split and join), run with
// ceazip-pea
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/MainWindow.h"
#include "app/ReportDialog.h"
#include "app/SecureDeleteDialog.h"
#include "app/SplitFileDialog.h"
#include "app/TaskDialog.h"

#include "core/Location.h"
#include "core/Settings.h"

#include <QAction>
#include <QTableWidget>
#include <QLineEdit>
#include <QGuiApplication>
#include <QFileDialog>
#include <QClipboard>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeView>

#include "WindowTestSupport.h"

using namespace ceazip;
using core::diskLocation;
using testsupport::readFile;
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

QByteArray noise(int size)
{
    QByteArray bytes(size, Qt::Uninitialized);
    quint32 x = 88172645u;
    for (char &c : bytes) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        c = char(x);
    }
    return bytes;
}

} // namespace

class TestFileTools : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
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
        writeFile(path("data.bin"), noise(2500));
        QVERIFY(QDir().mkpath(path("folder")));
        m_settings = std::make_unique<core::Settings>(m_tmp.filePath(QStringLiteral("CeaZip.conf")));
        m_window = std::make_unique<app::MainWindow>(*m_settings);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
        m_view = m_window->findChild<QTreeView *>(QStringLiteral("list"));
        m_window->navigate(diskLocation(m_work->path()));
        QTRY_VERIFY(names().contains(QStringLiteral("data.bin")));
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

    void actionsNeedTheRightSelection()
    {
        QAction *split = action("splitFile");
        QAction *join = action("joinFiles");
        QVERIFY(!split->isEnabled());
        QVERIFY(!join->isEnabled());
        select({QStringLiteral("data.bin")});
        QVERIFY(split->isEnabled());
        QVERIFY(!join->isEnabled()); // Not a .001 file.
        select({QStringLiteral("folder")});
        QVERIFY(!split->isEnabled());
        writeFile(path("other.bin"), "x");
        select({QStringLiteral("data.bin"), QStringLiteral("other.bin")});
        QVERIFY(!split->isEnabled()); // One file at a time, as PeaZip.
        writeFile(path("data.bin.001"), "x");
        select({QStringLiteral("data.bin.001")});
        QVERIFY(join->isEnabled());
    }

    void splitsAFile()
    {
        select({QStringLiteral("data.bin")});
        splitWith(1000, QStringLiteral("SHA256"));
        QCOMPARE(readFile(path("data.bin.001")), noise(2500).left(1000));
        QCOMPARE(readFile(path("data.bin.003")), noise(2500).mid(2000));
        QCOMPARE(readFile(path("data.bin.check")).left(4), QByteArray("rfs\x13"));
        QTRY_COMPARE(currentName(), QStringLiteral("data.bin.001"));
    }

    void splitTakesAFreeName()
    {
        writeFile(path("data.bin.001"), "mine");
        select({QStringLiteral("data.bin")});
        splitWith(1000, QStringLiteral("NOALGO"));
        QCOMPARE(readFile(path("data.bin.001")), QByteArray("mine"));
        QCOMPARE(readFile(path("data - 1.bin.002")), noise(2500).mid(1000, 1000));
        QVERIFY(!QFileInfo::exists(path("data - 1.bin.check")));
        QTRY_COMPARE(currentName(), QStringLiteral("data - 1.bin.001"));
    }

    void joinsFiles()
    {
        select({QStringLiteral("data.bin")});
        splitWith(1000, QStringLiteral("CRC32"));
        select({QStringLiteral("data.bin.001")});
        QVERIFY(runAction("joinFiles").contains(QStringLiteral("successfully")));
        // data.bin is there: the joined file takes a free name.
        QCOMPARE(readFile(path("data - 1.bin")), noise(2500));
        QTRY_COMPARE(currentName(), QStringLiteral("data - 1.bin"));
    }

    void joinReportsDamage()
    {
        select({QStringLiteral("data.bin")});
        splitWith(1000, QStringLiteral("CRC32"));
        QByteArray second = readFile(path("data.bin.002"));
        second[3] = char(second.at(3) ^ 1);
        writeFile(path("data.bin.002"), second);
        select({QStringLiteral("data.bin.001")});
        const QString text = runAction("joinFiles");
        QVERIFY2(!text.contains(QStringLiteral("successfully")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("Volume 2: wrong tag")), qPrintable(text));
    }

    void splitDialogOffersPresetsAndChecks()
    {
        app::SplitFileDialog dialog(path("data.bin"), 2500);
        auto *size = dialog.findChild<QComboBox *>(QStringLiteral("volumeSize"));
        auto *check = dialog.findChild<QComboBox *>(QStringLiteral("check"));
        QVERIFY(size && check);
        // PeaZip's default: no check.
        QCOMPARE(dialog.check(), QStringLiteral("NOALGO"));
        QVERIFY(check->findData(QStringLiteral("SHA256")) >= 0);
        size->setCurrentText(QStringLiteral("Floppy 1.44 MB"));
        QCOMPARE(dialog.volumeSize(), qint64(1457664));
    }

    void manyVolumesAreConfirmed()
    {
        // pea asks above 9999 volumes.
        app::SplitFileDialog dialog(path("data.bin"), 20000);
        dialog.setVolumeSize(1);
        bool asked = false;
        testsupport::whenShown<QMessageBox>(m_watchers.get(), [&](QMessageBox *box) {
            asked = true;
            box->button(QMessageBox::No)->click();
        });
        dialog.show();
        dialog.accept();
        QVERIFY(asked);
        QVERIFY(dialog.isVisible());
        QCOMPARE(dialog.result(), int(QDialog::Rejected));
        dialog.setVolumeSize(4); // 5000 volumes.
        asked = false;
        dialog.accept();
        QVERIFY(!asked);
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
    }

    void checksumsNeedASelection()
    {
        QAction *checksums = action("checksums");
        QVERIFY(!checksums->isEnabled());
        select({QStringLiteral("data.bin"), QStringLiteral("folder")});
        QVERIFY(checksums->isEnabled());
    }

    // PeaZip's report: the checksums in a table, to copy or save, and a
    // hash list as sha256sum reads it.
    void checksumsOfFilesAndFolders()
    {
        writeFile(path("folder/inner.txt"), "123456789");
        select({QStringLiteral("data.bin"), QStringLiteral("folder")});
        const QString sha = QString::fromLatin1(
            QCryptographicHash::hash(noise(2500), QCryptographicHash::Sha256).toHex());
        const QString list = path("SHA256.txt");
        QStringList rows;
        QString notes;
        QString copied;
        testsupport::whenShown<QFileDialog>(m_watchers.get(), [&list](QFileDialog *files) {
            files->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(list);
            static_cast<QDialog *>(files)->accept();
        });
        testsupport::whenShown<app::ReportDialog>(m_watchers.get(), [&](app::ReportDialog *report) {
            auto *table = report->findChild<QTableWidget *>(QStringLiteral("table"));
            int shaColumn = -1;
            for (int c = 0; c < table->columnCount(); ++c) {
                if (table->horizontalHeaderItem(c)->text() == QStringLiteral("SHA256"))
                    shaColumn = c;
            }
            for (int r = 0; r < table->rowCount(); ++r)
                rows << table->item(r, 0)->text() + QLatin1Char('=') + table->item(r, shaColumn)->text();
            notes = report->findChild<QLabel *>(QStringLiteral("notes"))->text();
            report->findChild<QPushButton *>(QStringLiteral("copy"))->click();
            copied = QGuiApplication::clipboard()->text();
            auto *algorithm = report->findChild<QComboBox *>(QStringLiteral("hashAlgorithm"));
            algorithm->setCurrentIndex(algorithm->findText(QStringLiteral("SHA256")));
            report->findChild<QPushButton *>(QStringLiteral("saveHashes"))->click();
            report->reject();
        });
        action("checksums")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(!rows.isEmpty(), 30000);
        QCOMPARE(rows.size(), 2);
        QVERIFY2(rows.contains(path("data.bin") + QLatin1Char('=') + sha), qPrintable(rows.join(QLatin1Char('\n'))));
        QVERIFY(notes.contains(QStringLiteral("Files: 2")));
        QVERIFY(copied.startsWith(QStringLiteral("File\tSize\t")));
        QVERIFY(copied.contains(sha));
        QTRY_VERIFY(QFile::exists(list));
        QVERIFY(testsupport::readFile(list).contains((sha + QStringLiteral("  data.bin\n")).toLatin1()));
        // The task's own window closed, its work shown in the report.
        QVERIFY(!visibleTaskDialog());
    }

    // Review finding: tens of thousands of selected files overflowed the
    // command line ("Argument list too long").
    void checksumsOfManyFiles()
    {
        const QString many = path("many");
        QVERIFY(QDir().mkpath(many));
        const QString stem(200, QLatin1Char('x'));
        for (int i = 0; i < 12000; ++i) {
            QFile file(many + QLatin1Char('/') + stem + QString::number(i));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        m_window->navigate(core::diskLocation(many));
        QTRY_COMPARE(m_view->model()->rowCount(m_view->rootIndex()), 12000);
        m_view->selectAll();
        int rows = 0;
        testsupport::whenShown<app::ReportDialog>(m_watchers.get(), [&rows](app::ReportDialog *report) {
            rows = report->findChild<QTableWidget *>(QStringLiteral("table"))->rowCount();
            report->reject();
        });
        action("checksums")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(rows > 0 || taskDialogFinished(), 120000);
        QCOMPARE(rows, 12000);
        QDir(many).removeRecursively();
    }

    // A file that cannot be read: the others' checksums still in the
    // report, the failure among its notes.
    void checksumsWithAnUnreadableFile()
    {
        writeFile(path("part/ok.txt"), "123456789");
        writeFile(path("part/locked.txt"), "secret");
        QVERIFY(QFile::setPermissions(path("part/locked.txt"), QFileDevice::Permissions()));
        if (QFile(path("part/locked.txt")).open(QIODevice::ReadOnly))
            QSKIP("Running with rights that read any file");
        select({QStringLiteral("part")});
        QStringList rows;
        QString notes;
        testsupport::whenShown<app::ReportDialog>(m_watchers.get(), [&](app::ReportDialog *report) {
            auto *table = report->findChild<QTableWidget *>(QStringLiteral("table"));
            for (int r = 0; r < table->rowCount(); ++r)
                rows << table->item(r, 0)->text();
            notes = report->findChild<QLabel *>(QStringLiteral("notes"))->text();
            report->reject();
        });
        action("checksums")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(!rows.isEmpty(), 30000);
        QCOMPARE(rows, QStringList{path("part/ok.txt")});
        QVERIFY2(notes.contains(QStringLiteral("locked.txt")), qPrintable(notes));
        QVERIFY(QFile::setPermissions(path("part/locked.txt"), QFile::ReadOwner | QFile::WriteOwner));
    }

    void compareNeedsTwoFiles()
    {
        QAction *compare = action("compareFiles");
        writeFile(path("copy.bin"), noise(2500));
        select({QStringLiteral("data.bin")});
        QVERIFY(!compare->isEnabled());
        select({QStringLiteral("data.bin"), QStringLiteral("folder")});
        QVERIFY(!compare->isEnabled());
        select({QStringLiteral("data.bin"), QStringLiteral("copy.bin")});
        QVERIFY(compare->isEnabled());
    }

    void comparesTwoFiles()
    {
        writeFile(path("copy.bin"), noise(2500));
        select({QStringLiteral("data.bin"), QStringLiteral("copy.bin")});
        QString text = runAction("compareFiles");
        QVERIFY2(text.contains(QStringLiteral("The files are identical")), qPrintable(text));
        QByteArray other = noise(2500);
        other[100] = char(other.at(100) ^ 1);
        writeFile(path("copy.bin"), other);
        text = runAction("compareFiles");
        // Byte 101: counted from 1, as PeaZip and cmp.
        QVERIFY2(text.contains(QStringLiteral("first at byte 101")), qPrintable(text));
    }

    void secureDeleteAsksFirst()
    {
        QAction *remove = action("secureDelete");
        QVERIFY(!remove->isEnabled());
        writeFile(path("folder/inside.txt"), "secret");
        select({QStringLiteral("data.bin"), QStringLiteral("folder")});
        QVERIFY(remove->isEnabled());
        // Cancelled: nothing goes.
        bool shown = false;
        testsupport::whenShown<app::SecureDeleteDialog>(m_watchers.get(), [&](app::SecureDeleteDialog *dialog) {
            shown = true;
            const QString listed = dialog->findChild<QLabel *>(QStringLiteral("items"))->text();
            QVERIFY(listed.contains(path("data.bin")));
            QVERIFY(listed.contains(path("folder")));
            // PeaZip's default: one pass of random data.
            QCOMPARE(dialog->level(), QStringLiteral("VERY_FAST"));
            QVERIFY(dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel)->isDefault());
            dialog->reject();
        });
        remove->trigger();
        QTRY_VERIFY(shown);
        QVERIFY(!visibleTaskDialog());
        QVERIFY(QFileInfo::exists(path("data.bin")));
        QVERIFY(QFileInfo::exists(path("folder/inside.txt")));
    }

    void secureDeletes()
    {
        writeFile(path("folder/inside.txt"), "secret");
        writeFile(path("kept.txt"), "kept");
        select({QStringLiteral("data.bin"), QStringLiteral("folder")});
        testsupport::whenShown<app::SecureDeleteDialog>(m_watchers.get(), [&](app::SecureDeleteDialog *dialog) {
            auto *box = dialog->findChild<QComboBox *>(QStringLiteral("level"));
            box->setCurrentIndex(box->findData(QStringLiteral("ZERO")));
            dialog->accept();
        });
        const QString text = runAction("secureDelete");
        QVERIFY2(text.contains(QStringLiteral("successfully")), qPrintable(text));
        QVERIFY(!QFileInfo::exists(path("data.bin")));
        QVERIFY(!QFileInfo::exists(path("folder")));
        QVERIFY(QFileInfo::exists(path("kept.txt")));
        QTRY_VERIFY(!names().contains(QStringLiteral("data.bin")));
    }

private:
    QString path(const QString &name) const { return m_work->filePath(name); }
    QString path(const char *name) const { return path(QString::fromUtf8(name)); }

    QAction *action(const char *name) const
    {
        auto *found = m_window->findChild<QAction *>(QString::fromUtf8(name));
        if (!found)
            qFatal("no %s action", name);
        return found;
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
        for (const QString &name : wanted)
            QTRY_VERIFY(names().contains(name));
        m_view->selectionModel()->clearSelection();
        const QAbstractItemModel *model = m_view->model();
        const QModelIndex root = m_view->rootIndex();
        for (int row = 0; row < model->rowCount(root); ++row) {
            const QModelIndex index = model->index(row, 0, root);
            if (wanted.contains(index.data().toString()))
                m_view->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        QCOMPARE(m_view->selectionModel()->selectedRows().size(), wanted.size());
    }

    // Triggers the action, waits for its task, closes the task window and
    // returns what it said.
    QString runAction(const char *name)
    {
        action(name)->trigger();
        if (!QTest::qWaitFor([] { return taskDialogFinished(); }, 30000))
            return QStringLiteral("(no task finished)");
        QStringList texts;
        for (const QLabel *label : visibleTaskDialog()->findChildren<QLabel *>())
            texts << label->text();
        for (const QWidget *widget : visibleTaskDialog()->findChildren<QWidget *>()) {
            if (widget->metaObject()->className() == QByteArray("QPlainTextEdit"))
                texts << widget->property("plainText").toString();
        }
        visibleTaskDialog()->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Close)->click();
        return texts.join(QLatin1Char('\n'));
    }

    void splitWith(qint64 bytes, const QString &check)
    {
        bool shown = false;
        testsupport::whenShown<app::SplitFileDialog>(m_watchers.get(), [&](app::SplitFileDialog *dialog) {
            shown = true;
            dialog->setVolumeSize(bytes);
            auto *box = dialog->findChild<QComboBox *>(QStringLiteral("check"));
            box->setCurrentIndex(box->findData(check));
            dialog->accept();
        });
        const QString text = runAction("splitFile");
        QVERIFY(shown);
        QVERIFY2(text.contains(QStringLiteral("successfully")), qPrintable(text));
    }

    QTemporaryDir m_tmp;
    std::unique_ptr<QTemporaryDir> m_work;
    std::unique_ptr<QObject> m_watchers;
    std::unique_ptr<core::Settings> m_settings;
    std::unique_ptr<app::MainWindow> m_window;
    QTreeView *m_view = nullptr;
};

QTEST_MAIN(TestFileTools)
#include "tst_filetools.moc"
