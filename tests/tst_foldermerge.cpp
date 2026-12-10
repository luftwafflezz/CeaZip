// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for moving extracted files into place (core/FolderMerge)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/FolderMerge.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>
#include <unistd.h>

using namespace ceazip::core;

namespace {

void write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QByteArray read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return "(missing)";
    return file.readAll();
}

} // namespace

class TestFolderMerge : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QString m_from;
    QString m_to;

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        m_from = m_dir.filePath(QStringLiteral("staged"));
        m_to = m_dir.filePath(QStringLiteral("out"));
        QDir(m_from).removeRecursively();
        QDir(m_to).removeRecursively();
    }

    void movesIntoANewFolder()
    {
        write(m_from + QStringLiteral("/a.txt"), "new");
        write(m_from + QStringLiteral("/sub/b.txt"), "b");
        QCOMPARE(mergeInto(m_from, m_to, OverwritePolicy::Skip), QStringList{});
        QCOMPARE(read(m_to + QStringLiteral("/a.txt")), QByteArray("new"));
        QCOMPARE(read(m_to + QStringLiteral("/sub/b.txt")), QByteArray("b"));
        QVERIFY(!QFileInfo::exists(m_from));
    }

    void policies_data()
    {
        QTest::addColumn<OverwritePolicy>("policy");
        QTest::addColumn<QByteArray>("atName");
        QTest::addColumn<QByteArray>("atNumbered");
        QTest::newRow("skip") << OverwritePolicy::Skip << QByteArray("old")
                              << QByteArray("(missing)");
        QTest::newRow("overwrite") << OverwritePolicy::Overwrite << QByteArray("new")
                                   << QByteArray("(missing)");
        QTest::newRow("rename extracted")
            << OverwritePolicy::RenameExtracted << QByteArray("old") << QByteArray("new");
        QTest::newRow("rename existing")
            << OverwritePolicy::RenameExisting << QByteArray("new") << QByteArray("old");
    }

    void policies()
    {
        QFETCH(OverwritePolicy, policy);
        QFETCH(QByteArray, atName);
        QFETCH(QByteArray, atNumbered);
        write(m_from + QStringLiteral("/sub/a.txt"), "new");
        write(m_from + QStringLiteral("/sub/other.txt"), "other");
        write(m_to + QStringLiteral("/sub/a.txt"), "old");
        write(m_to + QStringLiteral("/sub/kept.txt"), "kept");
        QCOMPARE(mergeInto(m_from, m_to, policy), QStringList{});
        QCOMPARE(read(m_to + QStringLiteral("/sub/a.txt")), atName);
        QCOMPARE(read(m_to + QStringLiteral("/sub/a_1.txt")), atNumbered);
        // Folders on both sides are merged, not treated as a clash.
        QCOMPARE(read(m_to + QStringLiteral("/sub/other.txt")), QByteArray("other"));
        QCOMPARE(read(m_to + QStringLiteral("/sub/kept.txt")), QByteArray("kept"));
        QVERIFY(!QFileInfo::exists(m_from));
    }

    void folderMeetsAFile()
    {
        write(m_from + QStringLiteral("/sub/b.txt"), "b");
        write(m_to + QStringLiteral("/sub"), "file");
        QCOMPARE(mergeInto(m_from, m_to, OverwritePolicy::RenameExtracted), QStringList{});
        QCOMPARE(read(m_to + QStringLiteral("/sub")), QByteArray("file"));
        QCOMPARE(read(m_to + QStringLiteral("/sub_1/b.txt")), QByteArray("b"));
    }

    void overwriteKeepsWhatIsOfAnotherKind_data()
    {
        QTest::addColumn<bool>("fileOverFolder");
        QTest::newRow("file over folder") << true;
        QTest::newRow("folder over file") << false;
    }

    void overwriteKeepsWhatIsOfAnotherKind()
    {
        // As 7-Zip -aoa: an error, not a folder deleted for a file.
        QFETCH(bool, fileOverFolder);
        if (fileOverFolder) {
            write(m_from + QStringLiteral("/docs"), "file");
            write(m_to + QStringLiteral("/docs/mine.txt"), "mine");
        } else {
            write(m_from + QStringLiteral("/docs/new.txt"), "new");
            write(m_to + QStringLiteral("/docs"), "mine");
        }
        QCOMPARE(mergeInto(m_from, m_to, OverwritePolicy::Overwrite),
                 QStringList{m_to + QStringLiteral("/docs")});
        if (fileOverFolder) {
            QCOMPARE(read(m_to + QStringLiteral("/docs/mine.txt")), QByteArray("mine"));
            QCOMPARE(read(m_from + QStringLiteral("/docs")), QByteArray("file"));
        } else {
            QCOMPARE(read(m_to + QStringLiteral("/docs")), QByteArray("mine"));
            QCOMPARE(read(m_from + QStringLiteral("/docs/new.txt")), QByteArray("new"));
        }
    }

    void namesQtCannotReadAreNotLostUnnoticed()
    {
        // unace writes DOS names as Latin-1 bytes, which are not UTF-8: Qt
        // does not list them, so they cannot be moved; reported, and kept.
        QVERIFY(QDir().mkpath(m_from));
        QVERIFY(QDir().mkpath(m_to));
        const QByteArray raw = QFile::encodeName(m_from) + "/B\xfc" "cher.txt";
        const int fd = ::open(raw.constData(), O_CREAT | O_WRONLY, 0644);
        QVERIFY(fd >= 0);
        ::close(fd);
        write(m_from + QStringLiteral("/plain.txt"), "plain");
        const QStringList failed = mergeInto(m_from, m_to, OverwritePolicy::Skip);
        QCOMPARE(read(m_to + QStringLiteral("/plain.txt")), QByteArray("plain"));
        QCOMPARE(failed, QStringList{m_from});
        QVERIFY(::access(raw.constData(), F_OK) == 0);
        ::unlink(raw.constData());
    }

    void reportsWhatCannotBeMoved()
    {
        write(m_from + QStringLiteral("/a.txt"), "new");
        QVERIFY(QDir().mkpath(m_to));
        QVERIFY(QFile::setPermissions(m_to, QFile::ReadOwner | QFile::ExeOwner));
        const QStringList failed = mergeInto(m_from, m_to, OverwritePolicy::Skip);
        QFile::setPermissions(m_to, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QCOMPARE(failed, QStringList{m_to + QStringLiteral("/a.txt")});
        // Left where it was: nothing is lost.
        QCOMPARE(read(m_from + QStringLiteral("/a.txt")), QByteArray("new"));
    }
};

QTEST_GUILESS_MAIN(TestFolderMerge)
#include "tst_foldermerge.moc"
