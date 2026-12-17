// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for deleting and secure deleting (PeaZip's WIPE)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/SecureDelete.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

using namespace ceazip::pea;

namespace {

bool writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray secret(int size)
{
    QByteArray bytes;
    while (bytes.size() < size)
        bytes += "secret ";
    return bytes.left(size);
}

QStringList everything(const QString &folder)
{
    QStringList found;
    QDirIterator it(folder, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories);
    while (it.hasNext())
        found << QDir(folder).relativeFilePath(it.next());
    found.sort();
    return found;
}

} // namespace

class TestSecureDelete : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    QString fresh(const QString &name)
    {
        const QString made = m_dir.filePath(name);
        QDir(made).removeRecursively();
        QDir().mkpath(made);
        return made;
    }

private slots:
    void levelNames()
    {
        QCOMPARE(wipeLevelNamed(QStringLiteral("very_fast")), WipeLevel::VeryFast);
        QCOMPARE(wipeLevelNamed(QStringLiteral("NONE")), WipeLevel::Quick); // pea's alias
        QCOMPARE(wipeLevelNamed(QStringLiteral("RECYCLE")), WipeLevel::Recycle);
        QVERIFY(!wipeLevelNamed(QStringLiteral("SOMEWHAT")));
        QCOMPARE(wipeLevelName(WipeLevel::VerySlow), QStringLiteral("VERY_SLOW"));
    }

    void deletesFilesAndFolders_data()
    {
        QTest::addColumn<WipeLevel>("level");
        for (WipeLevel level : {WipeLevel::Quick, WipeLevel::Zero, WipeLevel::One, WipeLevel::VeryFast,
                                WipeLevel::Fast, WipeLevel::Medium, WipeLevel::Slow, WipeLevel::VerySlow,
                                WipeLevel::Header})
            QTest::newRow(qPrintable(wipeLevelName(level))) << level;
    }

    void deletesFilesAndFolders()
    {
        QFETCH(WipeLevel, level);
        const QString dir = fresh(QStringLiteral("tree"));
        QVERIFY(writeFile(dir + QStringLiteral("/one.txt"), secret(100)));
        QVERIFY(writeFile(dir + QStringLiteral("/folder/a.txt"), secret(70000)));
        QVERIFY(writeFile(dir + QStringLiteral("/folder/sub/.hidden"), secret(5)));
        QVERIFY(writeFile(dir + QStringLiteral("/folder/empty.txt"), QByteArray()));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/folder/emptydir")));
        QVERIFY(writeFile(dir + QStringLiteral("/kept.txt"), "kept"));
        const WipeResult result =
            wipe({dir + QStringLiteral("/one.txt"), dir + QStringLiteral("/folder")}, level, {});
        QVERIFY2(result.ok(), qPrintable(result.failed.join(QLatin1Char('\n'))));
        QCOMPARE(result.files, 4);
        QCOMPARE(result.folders, 3);
        // Only what was asked; renamed copies are not left either.
        QCOMPARE(everything(dir), QStringList{"kept.txt"});
        QCOMPARE(readFile(dir + QStringLiteral("/kept.txt")), QByteArray("kept"));
    }

    void overwritesInPlace_data()
    {
        QTest::addColumn<WipeLevel>("level");
        QTest::addColumn<char>("fill"); // 0 for random
        QTest::newRow("zero") << WipeLevel::Zero << char(0);
        QTest::newRow("one") << WipeLevel::One << char(-1);
        QTest::newRow("very fast") << WipeLevel::VeryFast << char(1);
        QTest::newRow("slow") << WipeLevel::Slow << char(1);
    }

    // The data itself is overwritten, not a new copy: a reader holding the
    // file open sees it change.
    void overwritesInPlace()
    {
        QFETCH(WipeLevel, level);
        QFETCH(char, fill);
        const QString dir = fresh(QStringLiteral("inplace"));
        const QByteArray original = secret(200000);
        QVERIFY(writeFile(dir + QStringLiteral("/s.txt"), original));
        QFile held(dir + QStringLiteral("/s.txt"));
        QVERIFY(held.open(QIODevice::ReadOnly));
        const WipeResult result = wipe({dir + QStringLiteral("/s.txt")}, level, {});
        QVERIFY(result.ok());
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/s.txt")));
        QVERIFY(held.seek(0));
        const QByteArray now = held.readAll();
        QVERIFY(!now.contains("secret"));
        if (fill == 0 || fill == char(-1)) {
            QCOMPARE(now.size(), original.size());
            QCOMPARE(now, QByteArray(original.size(), fill));
        }
    }

    void headerOverwritesTheStartOnly()
    {
        const QString dir = fresh(QStringLiteral("header"));
        QVERIFY(writeFile(dir + QStringLiteral("/s.txt"), secret(200000)));
        QFile held(dir + QStringLiteral("/s.txt"));
        QVERIFY(held.open(QIODevice::ReadOnly));
        QVERIFY(wipe({dir + QStringLiteral("/s.txt")}, WipeLevel::Header, {}).ok());
        const QByteArray now = held.readAll();
        QVERIFY(!now.left(65536).contains("secret"));
        QVERIFY(now.mid(65536).contains("secret"));
    }

    void linksAreRemovedNotFollowed()
    {
        const QString dir = fresh(QStringLiteral("links"));
        QVERIFY(writeFile(dir + QStringLiteral("/outside/target.txt"), secret(50)));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/inside")));
        QVERIFY(QFile::link(dir + QStringLiteral("/outside/target.txt"), dir + QStringLiteral("/inside/file-link")));
        QVERIFY(QFile::link(dir + QStringLiteral("/outside"), dir + QStringLiteral("/inside/folder-link")));
        QVERIFY(QFile::link(dir + QStringLiteral("/outside/target.txt"), dir + QStringLiteral("/top-link")));
        const WipeResult result =
            wipe({dir + QStringLiteral("/inside"), dir + QStringLiteral("/top-link")}, WipeLevel::VeryFast, {});
        QVERIFY2(result.ok(), qPrintable(result.failed.join(QLatin1Char('\n'))));
        QCOMPARE(everything(dir), (QStringList{"outside", "outside/target.txt"}));
        QCOMPARE(readFile(dir + QStringLiteral("/outside/target.txt")), secret(50));
    }

    void hardLinkedFilesAreLeft()
    {
        // Overwriting would destroy the data under its other names too.
        const QString dir = fresh(QStringLiteral("hard"));
        QVERIFY(writeFile(dir + QStringLiteral("/a.txt"), secret(50)));
        QCOMPARE(::link(QFile::encodeName(dir + QStringLiteral("/a.txt")).constData(),
                        QFile::encodeName(dir + QStringLiteral("/b.txt")).constData()),
                 0);
        const WipeResult result = wipe({dir + QStringLiteral("/a.txt")}, WipeLevel::Zero, {});
        QVERIFY(!result.ok());
        QCOMPARE(result.failed.size(), 1);
        QVERIFY(result.failed.first().startsWith(dir + QStringLiteral("/a.txt")));
        QCOMPARE(readFile(dir + QStringLiteral("/a.txt")), secret(50));
        QCOMPARE(readFile(dir + QStringLiteral("/b.txt")), secret(50));
        // A plain delete removes just that name.
        QVERIFY(wipe({dir + QStringLiteral("/a.txt")}, WipeLevel::Quick, {}).ok());
        QCOMPARE(readFile(dir + QStringLiteral("/b.txt")), secret(50));
    }

    void failuresAreReportedAndTheRestGoes()
    {
        const QString dir = fresh(QStringLiteral("fail"));
        QVERIFY(writeFile(dir + QStringLiteral("/locked/in.txt"), secret(10)));
        QVERIFY(writeFile(dir + QStringLiteral("/free.txt"), secret(10)));
        QVERIFY(QFile::setPermissions(dir + QStringLiteral("/locked"),
                                      QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const WipeResult result = wipe({dir + QStringLiteral("/locked"), dir + QStringLiteral("/free.txt"),
                                        dir + QStringLiteral("/missing")},
                                       WipeLevel::VeryFast, {});
        QFile::setPermissions(dir + QStringLiteral("/locked"), QFileDevice::Permissions(0x7700));
        if (::geteuid() == 0)
            QSKIP("running as root: nothing is locked");
        QVERIFY(!result.ok());
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/free.txt")));
        // Left under its own names.
        QVERIFY(QFileInfo::exists(dir + QStringLiteral("/locked/in.txt")));
        QCOMPARE(QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"locked"});
        QVERIFY(result.failed.size() >= 2); // locked/in.txt (or locked), missing
        QVERIFY(result.failed.join(QLatin1Char('\n')).contains(QStringLiteral("missing")));
    }

    // Review finding: read-only files (all of .git/objects) could not be
    // opened to be overwritten, and were left with their folders.
    void readOnlyFilesAreWipedToo()
    {
        const QString dir = fresh(QStringLiteral("readonly"));
        QVERIFY(writeFile(dir + QStringLiteral("/repo/.git/objects/ab/cdef"), secret(100)));
        QVERIFY(QFile::setPermissions(dir + QStringLiteral("/repo/.git/objects/ab/cdef"), QFileDevice::ReadOwner));
        const WipeResult result = wipe({dir + QStringLiteral("/repo")}, WipeLevel::VeryFast, {});
        QVERIFY2(result.ok(), qPrintable(result.failed.join(QLatin1Char('\n'))));
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/repo")));
    }

    void trailingSlashLinksAreNotFollowed()
    {
        const QString dir = fresh(QStringLiteral("slash"));
        QVERIFY(writeFile(dir + QStringLiteral("/keep/data"), secret(50)));
        QVERIFY(QFile::link(dir + QStringLiteral("/keep"), dir + QStringLiteral("/link")));
        wipe({dir + QStringLiteral("/link/")}, WipeLevel::VeryFast, {});
        QCOMPARE(readFile(dir + QStringLiteral("/keep/data")), secret(50));
        QVERIFY(!QFileInfo(dir + QStringLiteral("/link")).isSymLink());
    }

    // A folder swapped for a link while it is wiped: what the link points
    // to is not touched.
    void swappedFoldersAreNotFollowed()
    {
        const QString dir = fresh(QStringLiteral("swap"));
        QVERIFY(writeFile(dir + QStringLiteral("/victim/zzz"), secret(50)));
        QVERIFY(writeFile(dir + QStringLiteral("/sel/aaa"), secret(300000)));
        QVERIFY(writeFile(dir + QStringLiteral("/sel/zzz"), secret(50)));
        bool swapped = false;
        wipe({dir + QStringLiteral("/sel")}, WipeLevel::VeryFast, [&](qint64 done, qint64) {
            if (!swapped && done > 0) {
                swapped = true;
                QDir().rename(dir + QStringLiteral("/sel"), dir + QStringLiteral("/moved"));
                QFile::link(dir + QStringLiteral("/victim"), dir + QStringLiteral("/sel"));
            }
            return true;
        });
        QVERIFY(swapped);
        QCOMPARE(readFile(dir + QStringLiteral("/victim/zzz")), secret(50));
        QVERIFY(QFileInfo(dir + QStringLiteral("/sel")).isSymLink());
    }

    void undecodableNamesAreDeletedToo()
    {
        const QString dir = fresh(QStringLiteral("raw"));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/q")));
        const QByteArray bad = QFile::encodeName(dir) + "/q/bad\xff";
        QVERIFY(writeFile(QFile::decodeName(QFile::encodeName(dir) + "/q/ok"), "x"));
        FILE *f = std::fopen(bad.constData(), "w");
        if (!f)
            QSKIP("the file system takes only UTF-8 names");
        std::fclose(f);
        const WipeResult result = wipe({dir + QStringLiteral("/q")}, WipeLevel::VeryFast, {});
        QVERIFY2(result.ok(), qPrintable(result.failed.join(QLatin1Char('\n'))));
        QCOMPARE(everything(dir), QStringList());
        QCOMPARE(result.files, 2);
    }

    void pipesAreDeleted()
    {
        const QString dir = fresh(QStringLiteral("pipe"));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/f")));
        QCOMPARE(::mkfifo(QFile::encodeName(dir + QStringLiteral("/f/p")).constData(), 0600), 0);
        const WipeResult result = wipe({dir + QStringLiteral("/f")}, WipeLevel::Quick, {});
        QVERIFY2(result.ok(), qPrintable(result.failed.join(QLatin1Char('\n'))));
        QCOMPARE(everything(dir), QStringList());
    }

    void dotsAreRefused()
    {
        const QString dir = fresh(QStringLiteral("dots"));
        QVERIFY(writeFile(dir + QStringLiteral("/sub/a"), secret(5)));
        const WipeResult result =
            wipe({dir + QStringLiteral("/sub/."), dir + QStringLiteral("/sub/..")}, WipeLevel::Quick, {});
        QCOMPARE(result.failed.size(), 2);
        QCOMPARE(readFile(dir + QStringLiteral("/sub/a")), secret(5));
    }

    void overlappingInputsAreDeletedOnce()
    {
        const QString dir = fresh(QStringLiteral("overlap"));
        QVERIFY(writeFile(dir + QStringLiteral("/f/a"), secret(5)));
        const WipeResult result = wipe({dir + QStringLiteral("/f/a"), dir + QStringLiteral("/f"),
                                        dir + QStringLiteral("/f/")},
                                       WipeLevel::VeryFast, {});
        QVERIFY2(result.ok(), qPrintable(result.failed.join(QLatin1Char('\n'))));
        QCOMPARE(everything(dir), QStringList());
    }

    // Another file system mounted inside a folder is left (as rm
    // --one-file-system). Needs user namespaces for a bind mount.
    void otherFileSystemsAreLeft()
    {
        const QString dir = fresh(QStringLiteral("mounts"));
        QVERIFY(writeFile(dir + QStringLiteral("/other/data"), secret(50)));
        QVERIFY(writeFile(dir + QStringLiteral("/outer/own"), secret(50)));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/outer/mnt")));
        const QString tool = QStringLiteral(CEAZIP_PEA_DIR "/ceazip-pea");
        QProcess shell;
        shell.start(QStringLiteral("unshare"),
                    {QStringLiteral("-rm"), QStringLiteral("sh"), QStringLiteral("-c"),
                     QStringLiteral("mount --bind \"$1/other\" \"$1/outer/mnt\" || exit 99; "
                                    "\"$2\" WIPE VERY_FAST \"$1/outer\"; exit 0"),
                     QStringLiteral("sh"), dir, tool});
        if (!shell.waitForFinished(30000) || shell.exitCode() != 0)
            QSKIP("no user namespaces for a bind mount here");
        QCOMPARE(readFile(dir + QStringLiteral("/other/data")), secret(50));
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/outer/own")));
    }

    void recycleMovesToTheTrash()
    {
        const QString dir = fresh(QStringLiteral("recycle"));
        const QString data = fresh(QStringLiteral("xdg-data"));
        qputenv("XDG_DATA_HOME", QFile::encodeName(data));
        QVERIFY(writeFile(dir + QStringLiteral("/gone.txt"), secret(10)));
        const WipeResult result = wipe({dir + QStringLiteral("/gone.txt")}, WipeLevel::Recycle, {});
        qunsetenv("XDG_DATA_HOME");
        if (!result.ok() && result.failed.join(QString()).contains(QStringLiteral("trash"), Qt::CaseInsensitive))
            QSKIP("no trash on this file system");
        QVERIFY2(result.ok(), qPrintable(result.failed.join(QLatin1Char('\n'))));
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/gone.txt")));
    }

    void stopping()
    {
        const QString dir = fresh(QStringLiteral("stop"));
        QVERIFY(writeFile(dir + QStringLiteral("/a.txt"), secret(300000)));
        QVERIFY(writeFile(dir + QStringLiteral("/b.txt"), secret(300000)));
        const WipeResult result = wipe({dir + QStringLiteral("/a.txt"), dir + QStringLiteral("/b.txt")},
                                       WipeLevel::VeryFast, [](qint64 done, qint64) { return done < 100000; });
        QVERIFY(result.stopped);
        QVERIFY(!result.ok());
        // b.txt was not reached.
        QCOMPARE(readFile(dir + QStringLiteral("/b.txt")), secret(300000));
    }
};

QTEST_GUILESS_MAIN(TestSecureDelete)
#include "tst_securedelete.moc"
