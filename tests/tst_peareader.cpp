// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the PEA reader, against archives made by PeaZip's own
// pea (tests/data/pea, made by tools/pea/make-fixtures.sh)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/PeaKdf.h"
#include "pea/PeaReader.h"

#include "HandMadePea.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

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

QString fixture(const QString &name)
{
    return QStringLiteral(CEAZIP_TEST_DATA_DIR "/pea/") + name;
}

// tools/pea/make-fixtures.sh's text.txt: two compression blocks.
QByteArray textContents()
{
    QByteArray text;
    for (int i = 0; i < 61112; ++i)
        text += QStringLiteral("compressible line %1\n").arg(i % 1000, 5, 10, QLatin1Char('0')).toLatin1();
    return text;
}

QStringList paths(const PeaResult &result)
{
    QStringList list;
    for (const PeaEntry &entry : result.entries)
        list << entry.path + (entry.folder ? QStringLiteral("/") : QString());
    list.sort();
    return list;
}

const QStringList kInPaths{"in/", "in/a.txt", "in/dir/", "in/dir/b.txt", "in/dir/empty/",
                           "in/dir/noise.bin", "in/dir/zero.txt", "in/text.txt"};

} // namespace

class TestPeaReader : public QObject
{
    Q_OBJECT

private slots:
    void readsEveryAlgorithm_data()
    {
        QTest::addColumn<QString>("algorithm");
        for (const char *name : {"NOALGO", "ADLER32", "CRC32", "CRC64", "MD5", "RIPEMD160", "SHA1",
                                 "SHA256", "SHA512", "WHIRLPOOL", "SHA3_256", "SHA3_512", "BLAKE2S",
                                 "BLAKE2B"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void readsEveryAlgorithm()
    {
        // Volume, stream and object checks all with the same algorithm.
        QFETCH(QString, algorithm);
        PeaOptions options;
        options.mode = PeaMode::Test;
        const PeaResult result = readPea(fixture(QStringLiteral("algo-%1.pea").arg(algorithm)), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(algorithmName(result.info.volumeAlgorithm), algorithm);
        QCOMPARE(algorithmName(result.info.streamAlgorithm), algorithm);
        QCOMPARE(algorithmName(result.info.objectAlgorithm), algorithm);
        QCOMPARE(result.info.compression, 2);
        QVERIFY(!result.info.encrypted);
        QCOMPARE(paths(result), kInPaths);
        const bool checked = algorithm != QStringLiteral("NOALGO");
        QCOMPARE(result.volumesOk.size(), 1);
        QCOMPARE(result.volumesOk.first(), checked ? std::optional<bool>(true) : std::nullopt);
        QCOMPARE(result.streamOk, checked ? std::optional<bool>(true) : std::nullopt);
        for (const PeaEntry &entry : result.entries)
            QCOMPARE(entry.tagOk, checked ? std::optional<bool>(true) : std::nullopt);
    }

    void listsWithoutChecking()
    {
        PeaOptions options; // List
        const PeaResult result = readPea(fixture(QStringLiteral("algo-SHA256.pea")), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(paths(result), kInPaths);
        QVERIFY(!result.streamOk);
        for (const PeaEntry &entry : result.entries) {
            QVERIFY(!entry.tagOk);
            QVERIFY(entry.storedName.endsWith(entry.path + (entry.folder ? QStringLiteral("/") : QString())));
            QVERIFY(entry.storedName.startsWith(QLatin1Char('/')));
            if (entry.path == QStringLiteral("in/text.txt"))
                QCOMPARE(entry.size, textContents().size());
            QVERIFY(entry.modified.isValid());
            QCOMPARE(entry.folder, bool(entry.attributes & 0x10));
        }
    }

    void extractsContents_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::newRow("store") << QStringLiteral("store.pea");
        QTest::newRow("fast") << QStringLiteral("fast.pea");
        QTest::newRow("normal") << QStringLiteral("algo-SHA256.pea");
        QTest::newRow("best") << QStringLiteral("best.pea");
        QTest::newRow("volumes") << QStringLiteral("split.000001.pea");
    }

    void extractsContents()
    {
        QFETCH(QString, archive);
        QTemporaryDir out;
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = out.path();
        const PeaResult result = readPea(fixture(archive), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        // store.pea holds in0: a.txt and dir/b.txt only.
        const QString in = out.filePath(archive == QStringLiteral("store.pea") ? QStringLiteral("in0")
                                                                             : QStringLiteral("in"));
        QCOMPARE(readFile(in + QStringLiteral("/a.txt")), QByteArray("hello\n"));
        QCOMPARE(readFile(in + QStringLiteral("/dir/b.txt")), QByteArray("world\n"));
        if (archive == QStringLiteral("store.pea"))
            return; // Only those two.
        QVERIFY(QFileInfo(in + QStringLiteral("/dir/zero.txt")).isFile());
        QCOMPARE(QFileInfo(in + QStringLiteral("/dir/zero.txt")).size(), 0);
        QVERIFY(QFileInfo(in + QStringLiteral("/dir/empty")).isDir());
        QCOMPARE(readFile(in + QStringLiteral("/text.txt")), textContents());
        QCOMPARE(readFile(in + QStringLiteral("/dir/noise.bin")),
                 readFile(QStringLiteral(CEAZIP_SOURCE_DIR "/tools/pea/incompressible.bin")));
        if (archive == QStringLiteral("split.000001.pea")) {
            QCOMPARE(result.volumesOk.size(), 9);
            for (const std::optional<bool> &ok : result.volumesOk)
                QCOMPARE(ok, std::optional<bool>(true));
        }
    }

    void inputsSideBySide()
    {
        // A folder and a file from elsewhere: each at the top, as unpea does.
        QTemporaryDir out;
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = out.path();
        const PeaResult result = readPea(fixture(QStringLiteral("two.pea")), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(paths(result), (QStringList{"a.txt", "dir/", "dir/b.txt"}));
        QCOMPARE(readFile(out.filePath(QStringLiteral("a.txt"))), QByteArray("hello\n"));
        QCOMPARE(readFile(out.filePath(QStringLiteral("dir/b.txt"))), QByteArray("world\n"));
    }

    void findsDamage()
    {
        // "hello" changed in a stored archive: its object, the stream and
        // the volume no longer match.
        QTemporaryDir dir;
        QByteArray bytes = readFile(fixture(QStringLiteral("store.pea")));
        const qsizetype at = bytes.indexOf("hello\n");
        QVERIFY(at > 0);
        bytes[at] = 'j';
        const QString damaged = dir.filePath(QStringLiteral("damaged.pea"));
        writeFile(damaged, bytes);
        PeaOptions options;
        options.mode = PeaMode::Test;
        const PeaResult result = readPea(damaged, options);
        QVERIFY(!result.ok());
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error)); // Read to the end.
        QCOMPARE(result.streamOk, std::optional<bool>(false));
        QCOMPARE(result.volumesOk, (QList<std::optional<bool>>{false}));
        for (const PeaEntry &entry : result.entries) {
            if (entry.folder)
                continue;
            QCOMPARE(entry.tagOk, std::optional<bool>(!entry.path.endsWith(QStringLiteral("a.txt"))));
        }
    }

    void missingVolumeIsNamed()
    {
        QTemporaryDir dir;
        for (int n = 1; n <= 9; ++n) {
            if (n == 5)
                continue;
            const QString name = QStringLiteral("split.%1.pea").arg(n, 6, 10, QLatin1Char('0'));
            QVERIFY(QFile::copy(fixture(name), dir.filePath(name)));
        }
        QCOMPARE(peaVolumes(dir.filePath(QStringLiteral("split.000001.pea"))).size(), 4);
        PeaOptions options;
        options.mode = PeaMode::Test;
        const PeaResult result = readPea(dir.filePath(QStringLiteral("split.000001.pea")), options);
        QVERIFY(!result.ok());
        QVERIFY2(result.error.contains(QStringLiteral("split.000005.pea")), qPrintable(result.error));
    }

    void cutArchiveIsAnError()
    {
        QTemporaryDir dir;
        const QByteArray bytes = readFile(fixture(QStringLiteral("algo-CRC32.pea")));
        for (const qsizetype size : {qsizetype(5), qsizetype(25), bytes.size() / 2, bytes.size() - 1}) {
            const QString cut = dir.filePath(QStringLiteral("cut.pea"));
            writeFile(cut, bytes.left(size));
            PeaOptions options;
            options.mode = PeaMode::Test;
            const PeaResult result = readPea(cut, options);
            QVERIFY(!result.ok());
            QVERIFY2(!result.error.isEmpty(), qPrintable(QString::number(size)));
        }
    }

    void notPea()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath(QStringLiteral("x.pea")), "not really PEA\n");
        const PeaResult result = readPea(dir.filePath(QStringLiteral("x.pea")), PeaOptions());
        QVERIFY(!result.ok());
        QVERIFY2(result.error.contains(QStringLiteral("not a PEA archive")), qPrintable(result.error));
    }

    void encryptedNeedsAPassword()
    {
        const PeaResult result = readPea(fixture(QStringLiteral("eax256.pea")), PeaOptions());
        QVERIFY(!result.ok());
        QVERIFY(result.passwordNeeded);
        QVERIFY(!result.wrongPassword);
        QVERIFY(result.info.encrypted);
        QCOMPARE(result.info.encryption, QStringLiteral("EAX256"));
        QVERIFY(result.entries.isEmpty());
    }

    void decryptsEveryEncryption_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QString>("encryption");
        for (const char *name : {"EAX", "TF", "SP", "HMAC", "EAX256", "TF256", "SP256", "TRIATS", "TRITSA",
                                 "TRISAT", "SRIATS", "SRITSA", "SRISAT", "HRIATS", "HRITSA", "HRISAT"}) {
            const QString encryption = QString::fromLatin1(name);
            QTest::newRow(name) << encryption.toLower() + QStringLiteral(".pea") << encryption;
        }
        // Iteration multiplier 1 (archive header byte 9).
        QTest::newRow("TRIATS1") << QStringLiteral("triats1.pea") << QStringLiteral("TRIATS");
    }

    void decryptsEveryEncryption()
    {
        QFETCH(QString, archive);
        QFETCH(QString, encryption);
        QTemporaryDir out;
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = out.path();
        options.password = "pw";
        const PeaResult result = readPea(fixture(archive), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY(result.info.encrypted);
        QCOMPARE(result.info.encryption, encryption);
        QCOMPARE(result.streamOk, std::optional<bool>(true));
        QCOMPARE(paths(result), (QStringList{"in0/", "in0/a.txt", "in0/dir/", "in0/dir/b.txt"}));
        QCOMPARE(readFile(out.filePath(QStringLiteral("in0/a.txt"))), QByteArray("hello\n"));
        QCOMPARE(readFile(out.filePath(QStringLiteral("in0/dir/b.txt"))), QByteArray("world\n"));
    }

    void listsWithThePassword()
    {
        PeaOptions options;
        options.password = "pw";
        const PeaResult result = readPea(fixture(QStringLiteral("triats.pea")), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(paths(result), (QStringList{"in0/", "in0/a.txt", "in0/dir/", "in0/dir/b.txt"}));
    }

    // Review finding: listing read the whole stream but never compared its
    // tag, so anyone could change the names shown, without the password.
    void tamperedListingIsAnError()
    {
        QTemporaryDir dir;
        const QString copy = dir.filePath(QStringLiteral("t.pea"));
        QVERIFY(QFile::copy(fixture(QStringLiteral("eax.pea")), copy));
        QVERIFY(QFile::setPermissions(copy, QFile::ReadOwner | QFile::WriteOwner));
        QFile file(copy);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QByteArray bytes = file.readAll();
        bytes[bytes.size() - 30] = char(bytes.at(bytes.size() - 30) ^ 0x20);
        QVERIFY(file.seek(0));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        PeaOptions options;
        options.password = "pw";
        const PeaResult result = readPea(copy, options);
        QVERIFY(!result.ok());
        QVERIFY(!result.error.isEmpty());
    }

    // Review finding: scrypt at multipliers 5-7 (1 GiB) runs some 13 s per
    // cipher and was not stopped midway: Stop is now heard within a moment.
    void scryptStopsSoon()
    {
        QElapsedTimer clock;
        clock.start();
        const std::optional<DerivedKey> key =
            deriveKey(Cipher::Aes, KeySchedule::Scrypt, 7, QByteArray("material"), QByteArray(16, 's'),
                      [&clock] { return clock.elapsed() < 200; });
        QVERIFY(!key);
        QVERIFY2(clock.elapsed() < 2000, qPrintable(QString::number(clock.elapsed())));
    }

    // Review finding: each stopped scrypt went on alone (1 GiB, some 13 s),
    // as many as were stopped, and the process could end under them. They
    // are counted, at most two at a time, and waited for at exit.
    void stoppedScryptsAreKept()
    {
        QElapsedTimer clock;
        auto stopSoon = [&clock] { return clock.elapsed() < 100; };
        for (int i = 0; i < 2; ++i) {
            clock.start();
            QVERIFY(!deriveKey(Cipher::Aes, KeySchedule::Scrypt, 5, QByteArray("m"), QByteArray(16, 's'), stopSoon));
        }
        QCOMPARE(scryptThreadsRunning(), 2);
        // A third waits for one of them; stopped meanwhile, it starts none.
        clock.start();
        QVERIFY(!deriveKey(Cipher::Aes, KeySchedule::Scrypt, 5, QByteArray("m"), QByteArray(16, 's'), stopSoon));
        QVERIFY(scryptThreadsRunning() <= 2);
        QTRY_COMPARE_WITH_TIMEOUT(scryptThreadsRunning(), 0, 120000);
    }

    void wrongPasswordIsReported_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::newRow("EAX") << QStringLiteral("eax.pea");
        QTest::newRow("HMAC") << QStringLiteral("hmac.pea");
        QTest::newRow("EAX256") << QStringLiteral("eax256.pea");
        QTest::newRow("TRIATS") << QStringLiteral("triats.pea");
        QTest::newRow("SRISAT") << QStringLiteral("srisat.pea");
    }

    void wrongPasswordIsReported()
    {
        QFETCH(QString, archive);
        QTemporaryDir out;
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = out.path();
        options.password = "pW";
        const PeaResult result = readPea(fixture(archive), options);
        QVERIFY(!result.ok());
        QVERIFY(result.wrongPassword);
        QVERIFY(!result.passwordNeeded);
        QVERIFY(result.entries.isEmpty());
        QVERIFY(QDir(out.path()).isEmpty());
    }

    void headersAreBoundToThePassword()
    {
        // The first 22 bytes are part of the key: a changed header reads as
        // a wrong password.
        QTemporaryDir dir;
        QByteArray bytes = readFile(fixture(QStringLiteral("eax256.pea")));
        bytes[5] = char(bytes.at(5) ^ 1); // Creating system.
        const QString changed = dir.filePath(QStringLiteral("changed.pea"));
        writeFile(changed, bytes);
        PeaOptions options;
        options.mode = PeaMode::Test;
        options.password = "pw";
        const PeaResult result = readPea(changed, options);
        QVERIFY(result.wrongPassword);
    }

    void encryptedDamageIsFound_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::newRow("EAX256") << QStringLiteral("eax256.pea");
        QTest::newRow("HMAC") << QStringLiteral("hmac.pea");
        QTest::newRow("TRIATS") << QStringLiteral("triats.pea");
    }

    void encryptedDamageIsFound()
    {
        // The stream tag's last byte (just before the volume tag, CRC32).
        QFETCH(QString, archive);
        QTemporaryDir dir;
        QByteArray bytes = readFile(fixture(archive));
        const qsizetype at = bytes.size() - 4 - 1;
        bytes[at] = char(bytes.at(at) ^ 0x80);
        const QString damaged = dir.filePath(QStringLiteral("damaged.pea"));
        writeFile(damaged, bytes);
        PeaOptions options;
        options.mode = PeaMode::Test;
        options.password = "pw";
        const PeaResult result = readPea(damaged, options);
        QVERIFY(!result.ok());
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.streamOk, std::optional<bool>(false));
    }

    void keyfileIsPartOfTheKey()
    {
        PeaOptions options;
        options.mode = PeaMode::Test;
        options.password = "pw";
        options.keyfile = fixture(QStringLiteral("keyfile.key"));
        PeaResult result = readPea(fixture(QStringLiteral("keyfile.pea")), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.entries.size(), 4);

        options.keyfile.clear();
        result = readPea(fixture(QStringLiteral("keyfile.pea")), options);
        QVERIFY(result.wrongPassword);

        options.keyfile = fixture(QStringLiteral("no-such.key"));
        result = readPea(fixture(QStringLiteral("keyfile.pea")), options);
        QVERIFY(!result.ok());
        QVERIFY(!result.wrongPassword);
        QVERIFY2(result.error.contains(QStringLiteral("no-such.key")), qPrintable(result.error));
    }

    void keyDerivationReportsAndStops()
    {
        // triats1.pea: 125,000-175,000 iterations per cipher. Progress is
        // asked as the keys are made, so Stop does not wait for them.
        int calls = 0;
        PeaOptions options;
        options.mode = PeaMode::Test;
        options.password = "pw";
        options.progress = [&calls](qint64, qint64) { return ++calls > 0; };
        PeaResult result = readPea(fixture(QStringLiteral("triats1.pea")), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY2(calls > 20, qPrintable(QString::number(calls)));

        calls = 0;
        options.progress = [&calls](qint64, qint64) { return ++calls < 6; };
        result = readPea(fixture(QStringLiteral("triats1.pea")), options);
        QVERIFY(result.stopped);
        QVERIFY(!result.wrongPassword);
        QVERIFY(result.entries.isEmpty());
        QCOMPARE(calls, 6);
    }

    void encryptedVolumes()
    {
        QTemporaryDir out;
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = out.path();
        options.password = "pw";
        const PeaResult result = readPea(fixture(QStringLiteral("locked-split.000001.pea")), options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumesOk.size(), 9);
        QCOMPARE(paths(result), kInPaths);
        QCOMPARE(readFile(out.filePath(QStringLiteral("in/text.txt"))), textContents());
    }

    void unsafeNamesAreRefused_data()
    {
        QTest::addColumn<QByteArray>("name");
        QTest::newRow("relative") << QByteArray("../outside.txt");
        QTest::newRow("dot dot") << QByteArray("/r/../../outside.txt");
        QTest::newRow("windows dot dot") << QByteArray("C:\\r\\..\\..\\outside.txt");
        QTest::newRow("no root") << QByteArray("outside.txt");
        // The system stops at NUL: "/r/ok.txt" would be written again.
        QTest::newRow("nul") << QByteArray("/r/ok.txt\0.evil", 16);
    }

    void unsafeNamesAreRefused()
    {
        QFETCH(QByteArray, name);
        QTemporaryDir dir;
        const QString archive = dir.filePath(QStringLiteral("evil.pea"));
        writeFile(archive, testsupport::peaArchive({{"/r/", {}, true}, {"/r/ok.txt", "ok\n"}, {name, "evil\n"}}));
        const QString out = dir.filePath(QStringLiteral("out/deeper"));
        QVERIFY(QDir().mkpath(out));
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = out;
        const PeaResult result = readPea(archive, options);
        QVERIFY(!result.ok());
        QVERIFY2(result.error.contains(QString::fromLatin1(name.left(name.indexOf('\0') < 0 ? name.size() : name.indexOf('\0')))),
                 qPrintable(result.error));
        QCOMPARE(readFile(out + QStringLiteral("/ok.txt")), QByteArray());
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("out/outside.txt"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("outside.txt"))));
        QVERIFY(!QFile::exists(out + QStringLiteral("/outside.txt")));
    }

    void windowsNames()
    {
        // Made on Windows: drive and backslashes.
        QTemporaryDir dir;
        const QString archive = dir.filePath(QStringLiteral("win.pea"));
        writeFile(archive, testsupport::peaArchive({{"C:\\data\\dir\\", {}, true},
                                                    {"C:\\data\\dir\\f.txt", "f\n"},
                                                    {"C:\\data\\dir\\sub\\", {}, true},
                                                    {"C:\\data\\dir\\sub\\g.txt", "g\n"}}));
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = dir.filePath(QStringLiteral("out"));
        QVERIFY(QDir().mkpath(options.outputFolder));
        const PeaResult result = readPea(archive, options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(paths(result), (QStringList{"dir/", "dir/f.txt", "dir/sub/", "dir/sub/g.txt"}));
        QCOMPARE(readFile(options.outputFolder + QStringLiteral("/dir/sub/g.txt")), QByteArray("g\n"));
    }

    void folderAfterFileFromElsewhere_data()
    {
        // pea writes objects in input order: a file given first, then a
        // folder from another directory. PeaZip puts the folder at the top.
        QTest::addColumn<QList<testsupport::PeaItem>>("items");
        QTest::addColumn<QStringList>("expected");
        QTest::newRow("shallower") << QList<testsupport::PeaItem>{
            {"/x/deep/deeper/f.txt", "f\n"}, {"/x/xy/", {}, true}, {"/x/xy/h.txt", "h\n"},
            {"/x/xy/in/", {}, true}, {"/x/xy/in/g.txt", "g\n"}}
            << QStringList{"f.txt", "xy/", "xy/h.txt", "xy/in/", "xy/in/g.txt"};
        QTest::newRow("longer name") << QList<testsupport::PeaItem>{
            {"/t3/aa/f.txt", "f\n"}, {"/t3/bbbbbbbbbbbb/", {}, true}, {"/t3/bbbbbbbbbbbb/s/", {}, true},
            {"/t3/bbbbbbbbbbbb/s/g.txt", "g\n"}}
            << QStringList{"bbbbbbbbbbbb/", "bbbbbbbbbbbb/s/", "bbbbbbbbbbbb/s/g.txt", "f.txt"};
        QTest::newRow("dots in a name") << QList<testsupport::PeaItem>{
            {"/q/a/f.txt", "f\n"}, {"/q/zz../", {}, true}, {"/q/zz../c/", {}, true},
            {"/q/zz../c/g.txt", "g\n"}}
            << QStringList{"f.txt", "zz../", "zz../c/", "zz../c/g.txt"};
    }

    void folderAfterFileFromElsewhere()
    {
        QFETCH(QList<testsupport::PeaItem>, items);
        QFETCH(QStringList, expected);
        QTemporaryDir dir;
        const QString archive = dir.filePath(QStringLiteral("mixed.pea"));
        writeFile(archive, testsupport::peaArchive(items));
        const QString out = dir.filePath(QStringLiteral("work/out"));
        QVERIFY(QDir().mkpath(out));
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = out;
        const PeaResult result = readPea(archive, options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(paths(result), expected);
        // Nothing beside the output folder.
        QCOMPARE(QDir(dir.filePath(QStringLiteral("work"))).entryList(QDir::AllEntries | QDir::NoDotAndDotDot),
                 QStringList{QStringLiteral("out")});
        for (const QString &path : expected) {
            if (!path.endsWith(QLatin1Char('/')))
                QVERIFY2(QFileInfo(out + QLatin1Char('/') + path).isFile(), qPrintable(path));
        }
    }

    void sameNameIsNumbered()
    {
        QTemporaryDir dir;
        const QString archive = dir.filePath(QStringLiteral("twice.pea"));
        writeFile(archive, testsupport::peaArchive({{"/r/a.txt", "first\n"}, {"/r/a.txt", "second\n"}}));
        PeaOptions options;
        options.mode = PeaMode::Extract;
        options.outputFolder = dir.filePath(QStringLiteral("out"));
        QVERIFY(QDir().mkpath(options.outputFolder));
        const PeaResult result = readPea(archive, options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(readFile(options.outputFolder + QStringLiteral("/a.txt")), QByteArray("first\n"));
        QCOMPARE(readFile(options.outputFolder + QStringLiteral("/a - 1.txt")), QByteArray("second\n"));
        QCOMPARE(result.entries.at(1).path, QStringLiteral("a - 1.txt"));
    }

    void stopsWhenAsked()
    {
        PeaOptions options;
        options.mode = PeaMode::Test;
        int calls = 0;
        options.progress = [&calls](qint64 done, qint64 total) {
            Q_ASSERT(done <= total);
            return ++calls < 2;
        };
        const PeaResult result = readPea(fixture(QStringLiteral("algo-SHA256.pea")), options);
        QVERIFY(result.stopped);
        QVERIFY(!result.ok());
    }
};

QTEST_GUILESS_MAIN(TestPeaReader)
#include "tst_peareader.moc"
