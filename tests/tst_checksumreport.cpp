// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/ChecksumReport
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ChecksumReport.h"

#include <QTest>

using namespace ceazip::core;

namespace {

// ceazip-pea CHECK's standard output (its progress goes to standard
// error).
const QString kOutput = QStringLiteral("/home/u/a.txt (6 bytes)\n"
                                       "  CRC32: 363a3020\n"
                                       "  SHA256: 5891b5b5\n"
                                       "/home/u/b c.txt (14795 bytes)\n"
                                       "  CRC32: d99e98fe\n"
                                       "  SHA256: adb42919\n"
                                       "/home/u/locked: cannot be read\n"
                                       "\n"
                                       "Files: 2\n"
                                       "Everything is OK.\n");

} // namespace

class TestChecksumReport : public QObject
{
    Q_OBJECT

private slots:
    void parses()
    {
        const ChecksumReport report = parseChecksumOutput(kOutput);
        QCOMPARE(report.algorithms, (QStringList{QStringLiteral("CRC32"), QStringLiteral("SHA256")}));
        QCOMPARE(report.rows.size(), 2);
        QCOMPARE(report.rows.at(1).path, QStringLiteral("/home/u/b c.txt"));
        QCOMPARE(report.rows.at(1).size, 14795);
        QCOMPARE(report.rows.at(1).hashes.value(QStringLiteral("SHA256")), QStringLiteral("adb42919"));
        QCOMPARE(report.notes, (QStringList{QStringLiteral("/home/u/locked: cannot be read"), QStringLiteral("Files: 2"),
                                            QStringLiteral("Everything is OK.")}));
    }

    // save_report: a header row, a row per file, then the notes; tsv and
    // txt by tabs, csv by the chosen separator (quoted when needed).
    void reportText()
    {
        const ChecksumReport report = parseChecksumOutput(kOutput);
        const QStringList tsv = report.text(ReportFormat::Tsv).split(QLatin1Char('\n'));
        QCOMPARE(tsv.at(0), QStringLiteral("File\tSize\tCRC32\tSHA256"));
        QCOMPARE(tsv.at(1), QStringLiteral("/home/u/a.txt\t6\t363a3020\t5891b5b5"));
        QVERIFY(tsv.contains(QStringLiteral("Everything is OK.")));
        const QStringList csv = report.text(ReportFormat::CsvComma).split(QLatin1Char('\n'));
        QCOMPARE(csv.at(0), QStringLiteral("File,Size,CRC32,SHA256"));
        QCOMPARE(csv.at(2), QStringLiteral("/home/u/b c.txt,14795,d99e98fe,adb42919"));
        ChecksumReport odd = report;
        odd.rows[0].path = QStringLiteral("/home/u/a,\"b\".txt");
        QCOMPARE(odd.text(ReportFormat::CsvComma).split(QLatin1Char('\n')).at(1),
                 QStringLiteral("\"/home/u/a,\"\"b\"\".txt\",6,363a3020,5891b5b5"));
        QCOMPARE(report.text(ReportFormat::CsvSemicolon).split(QLatin1Char('\n')).at(0),
                 QStringLiteral("File;Size;CRC32;SHA256"));
    }

    // save_hashfn: "hash  name" lines, as sha256sum reads them; names
    // relative to the folder the list is saved in.
    void hashList()
    {
        const ChecksumReport report = parseChecksumOutput(kOutput);
        QCOMPARE(report.hashList(QStringLiteral("SHA256"), QStringLiteral("/home/u")),
                 QStringLiteral("5891b5b5  a.txt\nadb42919  b c.txt\n"));
        QCOMPARE(report.hashList(QStringLiteral("SHA256"), QStringLiteral("/elsewhere")),
                 QStringLiteral("5891b5b5  ../home/u/a.txt\nadb42919  ../home/u/b c.txt\n"));
        QCOMPARE(report.hashList(QStringLiteral("MD5"), QStringLiteral("/home/u")), QString());
        // CRCs with the size, as PeaZip's save_hashfn and pea's CRC32SAVE.
        QCOMPARE(report.hashList(QStringLiteral("CRC32"), QStringLiteral("/home/u")),
                 QStringLiteral("363a3020 6 a.txt\nd99e98fe 14795 b c.txt\n"));
    }

    // The format a report is saved in: the typed extension's, else the
    // chosen file type's.
    void formatOfName()
    {
        QCOMPARE(reportFormatFor(QStringLiteral("/x/r.csv"), ReportFormat::Tsv), ReportFormat::CsvComma);
        QCOMPARE(reportFormatFor(QStringLiteral("/x/r.csv"), ReportFormat::CsvSemicolon), ReportFormat::CsvSemicolon);
        QCOMPARE(reportFormatFor(QStringLiteral("/x/r.TXT"), ReportFormat::CsvComma), ReportFormat::Txt);
        QCOMPARE(reportFormatFor(QStringLiteral("/x/r.tsv"), ReportFormat::Txt), ReportFormat::Tsv);
        QCOMPARE(reportFormatFor(QStringLiteral("/x/report"), ReportFormat::CsvSemicolon), ReportFormat::CsvSemicolon);
    }
};

QTEST_GUILESS_MAIN(TestChecksumReport)
#include "tst_checksumreport.moc"
