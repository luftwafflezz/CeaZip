// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/FileTypes
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/FileTypes.h"

#include <QSet>
#include <QTest>

using namespace ceazip::core;

Q_DECLARE_METATYPE(ceazip::core::FileTypeGroup)
Q_DECLARE_METATYPE(ceazip::core::Backend)

class TestFileTypes : public QObject
{
    Q_OBJECT

private slots:
    void typeCode_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<int>("code");

        QTest::newRow("7z") << "a.7z" << 0;
        QTest::newRow("upper case") << "/home/u/A.7Z" << 0;
        QTest::newRow("last extension") << "x.tar.gz" << 2;
        QTest::newRow("comic book rar") << "x.cbr" << 13;
        QTest::newRow("package") << "x.deb" << 120;
        QTest::newRow("disk image") << "x.iso" << 200;
        QTest::newRow("executable") << "setup.exe" << 500;
        QTest::newRow("office") << "x.docx" << 502;
        QTest::newRow("epub") << "x.epub" << 503;
        QTest::newRow("zstd") << "x.zst" << 5002;
        QTest::newRow("first volume") << "x.7z.001" << 10000;
        QTest::newRow("pea") << "x.pea" << 10001;
        QTest::newRow("unknown") << "x.txt" << -1;
        QTest::newRow("no extension") << "README" << -1;
        QTest::newRow("trailing dot") << "x." << -1;
        // The extension is the file name's, not a folder's.
        QTest::newRow("dot in folder") << "/home/u/dir.zip/file" << -1;
        QTest::newRow("dot in folder, file has one") << "/home/u/dir.v2/x.zip" << 6;
        // A file name that starts with a dot is all extension, as in
        // Free Pascal's ExtractFileExt.
        QTest::newRow("dot file") << "/home/u/.7z" << 0;

        // testext's special cases.
        QTest::newRow("rar first volume") << "x.rar.00" << 13;
        QTest::newRow("rar first volume, upper case") << "X.RAR.00" << 13;
        QTest::newRow(".00 after another type") << "x.zip.00" << -1;
        QTest::newRow(".00 alone") << "x.00" << -1;
        QTest::newRow("content file") << "/tmp/out/[Content]" << 108;
        QTest::newRow("content file, other case") << "[content]" << -1;
        QTest::newRow("split volume aa") << "x.aa" << 10000;
        QTest::newRow("split volume zaa") << "backup.zaa" << 10000;
        QTest::newRow("split volume, upper case") << "x.AA" << 10000;
        QTest::newRow("split volume ab") << "x.ab" << -1;
        QTest::newRow("too short for aa") << "x.a" << -1;
    }

    void typeCode()
    {
        QFETCH(QString, path);
        QFETCH(int, code);
        QCOMPARE(peazipTypeCode(path), code);
    }

    void group_data()
    {
        QTest::addColumn<int>("code");
        QTest::addColumn<FileTypeGroup>("group");

        QTest::newRow("unknown") << -1 << FileTypeGroup::Unknown;
        QTest::newRow("7z") << 0 << FileTypeGroup::Archive;
        QTest::newRow("ar") << 21 << FileTypeGroup::Archive;
        QTest::newRow("cab") << 100 << FileTypeGroup::Package;
        QTest::newRow("zim") << 137 << FileTypeGroup::Package;
        QTest::newRow("iso") << 200 << FileTypeGroup::DiskImage;
        QTest::newRow("scap") << 220 << FileTypeGroup::DiskImage;
        QTest::newRow("exe") << 500 << FileTypeGroup::NotUsuallyArchive;
        QTest::newRow("epub") << 503 << FileTypeGroup::NotUsuallyArchive;
        QTest::newRow("quad") << 1001 << FileTypeGroup::OtherBackend;
        QTest::newRow("zstd") << 5002 << FileTypeGroup::OtherBackend;
        QTest::newRow("split") << 10000 << FileTypeGroup::SplitVolume;
        QTest::newRow("pea") << 10001 << FileTypeGroup::Pea;
    }

    void group()
    {
        QFETCH(int, code);
        QFETCH(FileTypeGroup, group);
        QCOMPARE(fileTypeGroup(code), group);
    }

    void backend_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<Backend>("backend");

        QTest::newRow("7z") << "x.7z" << Backend::SevenZip;
        QTest::newRow("iso") << "x.iso" << Backend::SevenZip;
        QTest::newRow("exe") << "x.exe" << Backend::SevenZip;
        QTest::newRow("docx") << "x.docx" << Backend::SevenZip;
        QTest::newRow("first volume") << "x.001" << Backend::SevenZip;
        QTest::newRow("split aa") << "x.aa" << Backend::SevenZip;
        QTest::newRow("pea") << "x.pea" << Backend::Pea;
        QTest::newRow("zpaq") << "x.zpaq" << Backend::Zpaq;
        QTest::newRow("paq8f") << "x.paq8f" << Backend::Paq;
        QTest::newRow("paq8o") << "x.paq8o" << Backend::Paq;
        QTest::newRow("lpaq1") << "x.lpaq1" << Backend::Lpaq;
        QTest::newRow("lpaq8") << "x.lpaq8" << Backend::Lpaq;
        QTest::newRow("quad") << "x.quad" << Backend::Quad;
        QTest::newRow("balz") << "x.balz" << Backend::Quad;
        QTest::newRow("bcm") << "x.bcm" << Backend::Quad;
        QTest::newRow("ace") << "x.ace" << Backend::Ace;
        QTest::newRow("cba") << "x.cba" << Backend::Ace;
        QTest::newRow("arc") << "x.arc" << Backend::FreeArc;
        QTest::newRow("wrc") << "x.wrc" << Backend::FreeArc;
        QTest::newRow("brotli") << "x.br" << Backend::Brotli;
        QTest::newRow("zstd") << "x.tzst" << Backend::Zstd;
        QTest::newRow("unknown") << "x.txt" << Backend::None;
    }

    void backend()
    {
        QFETCH(QString, path);
        QFETCH(Backend, backend);
        QCOMPARE(backendFor(path), backend);
    }

    void opensAsArchive_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<bool>("browsePackages");
        QTest::addColumn<bool>("expected");

        QTest::newRow("zip") << "x.zip" << false << true;
        QTest::newRow("iso, browsing packages") << "x.iso" << true << true;
        QTest::newRow("iso, not browsing packages") << "x.iso" << false << false;
        QTest::newRow("deb, browsing packages") << "x.deb" << true << true;
        QTest::newRow("deb, not browsing packages") << "x.deb" << false << false;
        // 500 is outside 100..499: PeaZip browses executables either way.
        QTest::newRow("exe") << "x.exe" << false << true;
        QTest::newRow("docx") << "x.docx" << true << false;
        QTest::newRow("odt") << "x.odt" << true << false;
        QTest::newRow("epub") << "x.epub" << true << false;
        QTest::newRow("unknown") << "x.txt" << true << false;
        QTest::newRow("pea") << "x.pea" << false << true;
        QTest::newRow("zstd") << "x.zst" << false << true;
        QTest::newRow("first volume") << "x.7z.001" << false << true;
        QTest::newRow("rar first volume") << "x.rar.00" << false << true;
    }

    void opensAsArchive()
    {
        QFETCH(QString, path);
        QFETCH(bool, browsePackages);
        QFETCH(bool, expected);
        QCOMPARE(ceazip::core::opensAsArchive(path, browsePackages), expected);
    }

    void canBrowse_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<bool>("browsePackages");
        QTest::addColumn<bool>("expected");

        QTest::newRow("zip") << "x.zip" << false << true;
        QTest::newRow("iso, not browsing packages") << "x.iso" << false << false;
        QTest::newRow("iso, browsing packages") << "x.iso" << true << true;
        // Read by CeaZip itself.
        QTest::newRow("pea") << "x.pea" << true << true;
        QTest::newRow("pea volumes") << "x.000001.pea" << false << true;
        QTest::newRow("zstd") << "x.zst" << true << true;
        QTest::newRow("brotli") << "x.br" << false << true;
        QTest::newRow("zpaq") << "x.zpaq" << true << true;
        QTest::newRow("ace") << "x.ace" << false << true;
        QTest::newRow("text") << "x.txt" << true << false;
    }

    void canBrowse()
    {
        QFETCH(QString, path);
        QFETCH(bool, browsePackages);
        QFETCH(bool, expected);
        QCOMPARE(ceazip::core::canBrowse(path, browsePackages), expected);
    }

    void nameFilters()
    {
        const QStringList filters = archiveNameFilters();
        const QSet<QString> set(filters.begin(), filters.end());
        QCOMPARE(set.size(), filters.size());
        for (const QString &filter : filters) {
            QVERIFY2(filter.startsWith(QStringLiteral("*.")), qPrintable(filter));
            QVERIFY2(filter == filter.toLower(), qPrintable(filter));
        }
        // Review finding: zpaq, ACE, zstd, brotli and CeaZip's own PEA were
        // missing.
        const QStringList included{"*.7z", "*.zip", "*.cbr", "*.tgz", "*.deb", "*.iso",
                                   "*.exe", "*.001", "*.rar.00", "*.pea", "*.zpaq", "*.ace",
                                   "*.zst", "*.tzst", "*.br"};
        for (const QString &filter : included)
            QVERIFY2(set.contains(filter), qPrintable(filter));
        // Not opened as archives, or not with 7-Zip.
        const QStringList excluded{"*.docx", "*.epub", "*.arc", "*.00"};
        for (const QString &filter : excluded)
            QVERIFY2(!set.contains(filter), qPrintable(filter));
    }
};

QTEST_GUILESS_MAIN(TestFileTypes)
#include "tst_filetypes.moc"
