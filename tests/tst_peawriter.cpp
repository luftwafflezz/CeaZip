// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the PEA writer: read back by CeaZip, and by PeaZip's own
// pea where it is installed
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/PeaReader.h"
#include "pea/PeaWriter.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>
#include <unistd.h>

using namespace ceazip::pea;

namespace {

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(contents), contents.size());
}

// Every file and folder below folder, '/'-separated, folders ending in '/',
// with the files' contents.
QMap<QString, QByteArray> tree(const QString &folder)
{
    QMap<QString, QByteArray> found;
    QDirIterator it(folder, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString relative = QDir(folder).relativeFilePath(path);
        if (it.fileInfo().isDir())
            found.insert(relative + QLatin1Char('/'), QByteArray());
        else
            found.insert(relative, readFile(path));
    }
    return found;
}

QByteArray noise(int size)
{
    QByteArray bytes(size, Qt::Uninitialized);
    quint32 x = 2463534242u;
    for (char &c : bytes) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        c = char(x);
    }
    return bytes;
}

// src/: a text file over two compression blocks, noise, an empty file, an
// empty folder, a hidden file, a non-ASCII name.
void makeInputs(const QString &root)
{
    QByteArray text;
    for (int i = 0; i < 70000; ++i)
        text += "line " + QByteArray::number(i % 977) + '\n';
    writeFile(root + QStringLiteral("/src/text.txt"), text);
    writeFile(root + QStringLiteral("/src/dir/noise.bin"), noise(300000));
    writeFile(root + QStringLiteral("/src/dir/zero.txt"), QByteArray());
    writeFile(root + QStringLiteral("/src/.hidden"), "h\n");
    writeFile(root + QStringLiteral("/src/dir/caffè.txt"), "c\n");
    QVERIFY(QDir().mkpath(root + QStringLiteral("/src/dir/empty")));
    writeFile(root + QStringLiteral("/one.txt"), "one\n");
}

QString peazip()
{
    return QStandardPaths::findExecutable(QStringLiteral("pea"));
}

// PeaZip's pea extracting archive into a folder made beside it; true when
// it says everything is OK.
bool peazipExtracts(const QString &archive, const QString &output, const QString &password = {},
                    const QString &keyfile = {})
{
    QProcess pea;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    pea.setProcessEnvironment(env);
    pea.start(peazip(), {QStringLiteral("UNPEA"), archive, output, QStringLiteral("RESETDATE"),
                         QStringLiteral("RESETATTR"), QStringLiteral("EXTRACT2DIR"), QStringLiteral("BATCH"),
                         password.isEmpty() ? QStringLiteral("default") : password,
                         keyfile.isEmpty() ? QStringLiteral("NOKEYFILE") : keyfile});
    if (!pea.waitForFinished(60000)) {
        pea.kill();
        pea.waitForFinished();
        return false;
    }
    return pea.exitCode() == 0 && QFileInfo(output).isDir();
}

} // namespace

class TestPeaWriter : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    QString path(const QString &name) const { return m_dir.filePath(name); }

    PeaWriteOptions options(const QString &name) const
    {
        PeaWriteOptions options;
        options.archive = path(name);
        options.inputs = {path(QStringLiteral("src")), path(QStringLiteral("one.txt"))};
        return options;
    }

    // Extracts with CeaZip into a new folder and compares with the inputs.
    void readsBack(const QStringList &volumes, const QByteArray &password = {})
    {
        QTemporaryDir out;
        PeaOptions read;
        read.mode = PeaMode::Extract;
        read.outputFolder = out.path();
        read.password = password;
        const PeaResult result = readPea(volumes.first(), read);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumesOk.size(), volumes.size());
        QCOMPARE(tree(out.filePath(QStringLiteral("src"))), tree(path(QStringLiteral("src"))));
        QCOMPARE(readFile(out.filePath(QStringLiteral("one.txt"))), QByteArray("one\n"));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        makeInputs(m_dir.path());
    }

    void writesWhatItReads_data()
    {
        QTest::addColumn<int>("compression");
        QTest::addColumn<Algorithm>("volume");
        QTest::addColumn<Algorithm>("stream");
        QTest::addColumn<Algorithm>("object");
        QTest::newRow("store") << 0 << Algorithm::Crc32 << Algorithm::Sha256 << Algorithm::Crc64;
        QTest::newRow("fast") << 1 << Algorithm::Adler32 << Algorithm::Blake2b << Algorithm::Md5;
        QTest::newRow("normal") << 2 << Algorithm::Crc32 << Algorithm::Crc32 << Algorithm::Crc32;
        QTest::newRow("best") << 3 << Algorithm::Whirlpool << Algorithm::Sha3_512 << Algorithm::Ripemd160;
        QTest::newRow("unchecked") << 2 << Algorithm::None << Algorithm::None << Algorithm::None;
    }

    void writesWhatItReads()
    {
        QFETCH(int, compression);
        QFETCH(Algorithm, volume);
        QFETCH(Algorithm, stream);
        QFETCH(Algorithm, object);
        PeaWriteOptions write = options(QStringLiteral("rt-%1").arg(QTest::currentDataTag()));
        write.compression = compression;
        write.volumeAlgorithm = volume;
        write.streamAlgorithm = stream;
        write.objectAlgorithm = object;
        const PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumes, QStringList{write.archive + QStringLiteral(".pea")});
        readsBack(result.volumes);
    }

    void headerAndNamesAsPeaZip()
    {
        PeaWriteOptions write = options(QStringLiteral("header"));
        write.compression = 0;
        write.inputs = {path(QStringLiteral("src/dir"))};
        const PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        const QByteArray bytes = readFile(result.volumes.first());
        // EA, version 1, revision 6, CRC32 volumes, 0, Linux, Unix time,
        // system names, CPU, multiplier 0.
        QCOMPARE(bytes.left(8), QByteArray::fromHex("ea01060200333001"));
        QCOMPARE(bytes.at(9), '\0');
        QCOMPARE(bytes.mid(10, 10), QByteArray::fromHex("0000504f440000000202"));
        const QString dir = QDir::cleanPath(QFileInfo(path(QStringLiteral("src/dir"))).absoluteFilePath());
        QVERIFY(bytes.contains((dir + QStringLiteral("/")).toUtf8()));
        QVERIFY(bytes.contains((dir + QStringLiteral("/caffè.txt")).toUtf8()));

        PeaOptions list;
        list.mode = PeaMode::Test;
        const PeaResult read = readPea(result.volumes.first(), list);
        QVERIFY2(read.ok(), qPrintable(read.error));
        for (const PeaEntry &entry : read.entries) {
            QCOMPARE(entry.attributes, entry.folder ? 0x30u : 0x20u);
            QCOMPARE(entry.modified.toSecsSinceEpoch(),
                     QFileInfo(entry.storedName).lastModified().toSecsSinceEpoch());
        }
        // The folder first, then its contents by name.
        QCOMPARE(read.entries.first().storedName, dir + QStringLiteral("/"));
    }

    void volumes()
    {
        PeaWriteOptions write = options(QStringLiteral("split"));
        write.volumeSize = 100000;
        const PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY(result.volumes.size() > 2);
        for (int i = 0; i < result.volumes.size(); ++i) {
            QCOMPARE(result.volumes.at(i), write.archive + QStringLiteral(".%1.pea").arg(i + 1, 6, 10, QLatin1Char('0')));
            if (i + 1 < result.volumes.size())
                QCOMPARE(QFileInfo(result.volumes.at(i)).size(), 100000);
            else
                QVERIFY(QFileInfo(result.volumes.at(i)).size() <= 100000);
        }
        readsBack(result.volumes);
    }

    void encrypts_data()
    {
        QTest::addColumn<QString>("encryption");
        QTest::addColumn<int>("multiplier");
        for (const char *name : {"EAX", "TF", "SP", "HMAC", "EAX256", "TF256", "SP256", "TRIATS", "TRITSA",
                                 "TRISAT", "SRIATS", "SRITSA", "SRISAT", "HRIATS", "HRITSA", "HRISAT"})
            QTest::newRow(name) << QString::fromLatin1(name) << 0;
        QTest::newRow("TRIATS1") << QStringLiteral("TRIATS") << 1;
    }

    void encrypts()
    {
        QFETCH(QString, encryption);
        QFETCH(int, multiplier);
        PeaWriteOptions write = options(QStringLiteral("enc-%1").arg(QTest::currentDataTag()));
        write.encryption = encryption;
        write.multiplier = multiplier;
        write.password = "pässword";
        const PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        // Names are not readable.
        QVERIFY(!readFile(result.volumes.first()).contains("text.txt"));
        readsBack(result.volumes, "pässword");
        PeaOptions wrong;
        wrong.password = "password";
        QVERIFY(readPea(result.volumes.first(), wrong).wrongPassword);
    }

    // Review finding: PeaZip stops with a range error on a cascade whose
    // key material (password, header, keyfile) is over 128 bytes, so such
    // archives are not made.
    void cascadeKeyMaterialFitsPeazip()
    {
        PeaWriteOptions write = options(QStringLiteral("fits"));
        write.encryption = QStringLiteral("TRIATS");
        write.password = QByteArray(106, 'p');
        PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        write = options(QStringLiteral("long"));
        write.encryption = QStringLiteral("SRIATS");
        write.password = QByteArray(107, 'p');
        result = writePea(write);
        QVERIFY(!result.ok());
        QVERIFY2(result.error.contains(QStringLiteral("PeaZip")), qPrintable(result.error));
        QVERIFY(!QFileInfo::exists(write.archive + QStringLiteral(".pea")));
        writeFile(path(QStringLiteral("big.key")), noise(300));
        write = options(QStringLiteral("keyed-cascade"));
        write.encryption = QStringLiteral("TRIATS");
        write.password = "pw";
        write.keyfile = path(QStringLiteral("big.key"));
        QVERIFY(!writePea(write).ok());
        QCOMPARE(peaCascadeFits(106, 0), true);
        QCOMPARE(peaCascadeFits(107, 0), false);
        QCOMPARE(peaCascadeFits(2, 100), true);
        QCOMPARE(peaCascadeFits(2, 105), false);
        QCOMPARE(peaCascadeFits(0, 5000), false);
    }

    // Review finding: a stream ending just where a volume does got one
    // more volume holding only its tag (PeaZip writes none).
    void exactVolumeMakesNoTagOnlyVolume()
    {
        writeFile(path(QStringLiteral("exact/a.txt")), "hello\n");
        PeaWriteOptions write = options(QStringLiteral("whole"));
        write.inputs = {path(QStringLiteral("exact/a.txt"))};
        PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        const qint64 size = QFileInfo(result.volumes.first()).size();
        write.archive = path(QStringLiteral("exact-split"));
        write.volumeSize = size;
        result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumes.size(), 1);
        QCOMPARE(QFileInfo(result.volumes.first()).size(), size);
        write.archive = path(QStringLiteral("exact-half"));
        write.volumeSize = (size - 4) / 2 + 4;
        if ((size - 4) % 2 == 0) {
            result = writePea(write);
            QVERIFY2(result.ok(), qPrintable(result.error));
            QCOMPARE(result.volumes.size(), 2);
        }
    }

    void multiplierIsAByte()
    {
        PeaWriteOptions write = options(QStringLiteral("toomuch"));
        write.encryption = QStringLiteral("TRIATS");
        write.password = "pw";
        write.multiplier = 256;
        QVERIFY(!writePea(write).ok());
        QVERIFY(!QFileInfo::exists(write.archive + QStringLiteral(".pea")));
    }

    void needsAPasswordToEncrypt()
    {
        PeaWriteOptions write = options(QStringLiteral("nopw"));
        write.encryption = QStringLiteral("EAX256");
        const PeaWriteResult result = writePea(write);
        QVERIFY(!result.ok());
        QVERIFY(!QFileInfo::exists(write.archive + QStringLiteral(".pea")));
    }

    void keyfile()
    {
        writeFile(path(QStringLiteral("key.bin")), noise(5000));
        PeaWriteOptions write = options(QStringLiteral("keyed"));
        write.encryption = QStringLiteral("SP256");
        write.password = "pw";
        write.keyfile = path(QStringLiteral("key.bin"));
        const PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        PeaOptions read;
        read.mode = PeaMode::Test;
        read.password = "pw";
        QVERIFY(readPea(result.volumes.first(), read).wrongPassword);
        read.keyfile = write.keyfile;
        const PeaResult opened = readPea(result.volumes.first(), read);
        QVERIFY2(opened.ok(), qPrintable(opened.error));
    }

    void missingInputsAreSkipped()
    {
        PeaWriteOptions write = options(QStringLiteral("skip"));
        write.inputs << path(QStringLiteral("no-such-file"));
        const PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.skipped, QStringList{path(QStringLiteral("no-such-file"))});
        readsBack(result.volumes);

        write = options(QStringLiteral("nothing"));
        write.inputs = {path(QStringLiteral("no-such-file"))};
        const PeaWriteResult none = writePea(write);
        QVERIFY(!none.ok());
        QVERIFY(none.volumes.isEmpty());
        QVERIFY(!QFileInfo::exists(write.archive + QStringLiteral(".pea")));
    }

    void unreadableFolderIsSkipped()
    {
        // Not stored as an empty folder as if that were all it held.
        const QString root = path(QStringLiteral("locked-in"));
        writeFile(root + QStringLiteral("/locked/secret.txt"), "s\n");
        writeFile(root + QStringLiteral("/open.txt"), "o\n");
        QVERIFY(QFile::setPermissions(root + QStringLiteral("/locked"), QFileDevice::Permissions()));
        const bool readable = QDir(root + QStringLiteral("/locked")).entryList(QDir::Files).size() == 1;
        if (readable) {
            QFile::setPermissions(root + QStringLiteral("/locked"), QFileDevice::Permissions(0x7700));
            QSKIP("running as a user who reads anything");
        }
        PeaWriteOptions write = options(QStringLiteral("locked"));
        write.inputs = {root};
        const PeaWriteResult result = writePea(write);
        QFile::setPermissions(root + QStringLiteral("/locked"), QFileDevice::Permissions(0x7700));
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.skipped, QStringList{QDir::cleanPath(root + QStringLiteral("/locked"))});
        PeaOptions list;
        const PeaResult read = readPea(result.volumes.first(), list);
        QStringList stored;
        for (const PeaEntry &entry : read.entries)
            stored << entry.path;
        QCOMPARE(stored, (QStringList{"locked-in", "locked-in/open.txt"}));
    }

    void undecodableNamesAreSkipped()
    {
        // Names that are not UTF-8 cannot be stored by name: reported,
        // not silently left out.
        const QString root = path(QStringLiteral("odd-names"));
        writeFile(root + QStringLiteral("/good.txt"), "g\n");
        const QByteArray bad = QFile::encodeName(root) + "/bad\xff.txt";
        const int fd = ::open(bad.constData(), O_CREAT | O_WRONLY, 0644);
        if (fd < 0)
            QSKIP("the file system takes only UTF-8 names");
        ::close(fd);
        PeaWriteOptions write = options(QStringLiteral("odd"));
        write.inputs = {root};
        const PeaWriteResult result = writePea(write);
        ::unlink(bad.constData());
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.skipped.size(), 1);
        QVERIFY2(result.skipped.first().startsWith(QDir::cleanPath(root) + QStringLiteral("/bad")),
                 qPrintable(result.skipped.first()));
        QCOMPARE(result.objects, 2);
    }

    void stopLeavesNothing()
    {
        PeaWriteOptions write = options(QStringLiteral("stopped"));
        write.volumeSize = 50000;
        int calls = 0;
        write.progress = [&calls](qint64, qint64) { return ++calls < 3; };
        const PeaWriteResult result = writePea(write);
        QVERIFY(result.stopped);
        QVERIFY(!result.ok());
        QVERIFY(QDir(m_dir.path()).entryList({QStringLiteral("stopped*")}).isEmpty());
    }

    void peazipReadsIt_data()
    {
        QTest::addColumn<int>("compression");
        QTest::addColumn<qint64>("volumeSize");
        QTest::addColumn<QString>("encryption");
        QTest::addColumn<int>("multiplier");
        QTest::newRow("store") << 0 << qint64(0) << QString() << 0;
        QTest::newRow("best volumes") << 3 << qint64(70000) << QString() << 0;
        for (const char *name : {"EAX", "TF", "SP", "HMAC", "EAX256", "TF256", "SP256", "TRIATS", "TRITSA",
                                 "TRISAT", "SRIATS", "SRITSA", "SRISAT", "HRIATS", "HRITSA", "HRISAT"})
            QTest::newRow(name) << 2 << qint64(0) << QString::fromLatin1(name) << 0;
        QTest::newRow("TRISAT2 volumes") << 1 << qint64(90000) << QStringLiteral("TRISAT") << 2;
    }

    void peazipReadsIt()
    {
        if (peazip().isEmpty())
            QSKIP("PeaZip's pea is not installed");
        QFETCH(int, compression);
        QFETCH(qint64, volumeSize);
        QFETCH(QString, encryption);
        QFETCH(int, multiplier);
        QTemporaryDir out;
        PeaWriteOptions write;
        write.archive = out.filePath(QStringLiteral("made"));
        write.inputs = {path(QStringLiteral("src")), path(QStringLiteral("one.txt"))};
        write.compression = compression;
        write.volumeSize = volumeSize;
        write.encryption = encryption;
        write.multiplier = multiplier;
        if (!encryption.isEmpty())
            write.password = "pw";
        const PeaWriteResult result = writePea(write);
        QVERIFY2(result.ok(), qPrintable(result.error));
        const QString extracted = out.filePath(QStringLiteral("by-peazip"));
        QVERIFY(peazipExtracts(result.volumes.first(), extracted, encryption.isEmpty() ? QString() : QStringLiteral("pw")));
        QCOMPARE(tree(extracted + QStringLiteral("/src")), tree(path(QStringLiteral("src"))));
        QCOMPARE(readFile(extracted + QStringLiteral("/one.txt")), QByteArray("one\n"));
    }
};

QTEST_GUILESS_MAIN(TestPeaWriter)
#include "tst_peawriter.moc"
