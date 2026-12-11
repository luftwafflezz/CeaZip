// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/ZipComment
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ZipComment.h"
#include "core/backends/SevenZipLocator.h"

#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

namespace {

// An empty zip archive: the end of central directory record alone (22
// bytes), then the comment.
QByteArray emptyZip(const QByteArray &comment = {})
{
    QByteArray eocd("PK\x05\x06", 4);
    eocd += QByteArray(16, '\0');
    eocd += char(comment.size() & 0xFF);
    eocd += char((comment.size() >> 8) & 0xFF);
    return eocd + comment;
}

} // namespace

class TestZipComment : public QObject
{
    Q_OBJECT

private slots:
    void init() { QVERIFY(m_dir.isValid()); }

    void readsTheComment()
    {
        write(QByteArray("some data before") + emptyZip("hello\r\nworld"));
        const std::optional<ZipComment> comment = readZipComment(path());
        QVERIFY(comment);
        QCOMPARE(comment->bytes, QByteArray("hello\r\nworld"));
        QCOMPARE(comment->position, qint64(16 + 20));
        QCOMPARE(comment->text(), QStringLiteral("hello\r\nworld"));
    }

    void noComment()
    {
        write(emptyZip());
        const std::optional<ZipComment> comment = readZipComment(path());
        QVERIFY(comment);
        QVERIFY(comment->bytes.isEmpty());
    }

    // No record whose comment reaches the end of the file: not a zip
    // archive whose comment can be read (as readzipcomment).
    void notAZip()
    {
        write("just text, long enough to be looked at");
        QCOMPARE(readZipComment(path()), std::nullopt);
        write(emptyZip("abc") + "trailing");
        QCOMPARE(readZipComment(path()), std::nullopt);
        QCOMPARE(readZipComment(m_dir.filePath(QStringLiteral("none.zip"))), std::nullopt);
    }

    // A comment holding the record's signature: the record is the one
    // whose comment ends the file.
    void signatureInsideTheComment()
    {
        const QByteArray tricky = QByteArray("before PK\x05\x06", 11) + QByteArray(30, 'x');
        write(emptyZip(tricky));
        QCOMPARE(readZipComment(path())->bytes, tricky);
    }

    void writesAComment()
    {
        write(QByteArray("data") + emptyZip("old"));
        const ZipComment old = *readZipComment(path());
        QCOMPARE(writeZipComment(path(), old, QByteArray("a new, longer comment")), CommentWrite::Written);
        QCOMPARE(read(), QByteArray("data") + emptyZip("a new, longer comment"));
        // Shorter: the rest is cut off.
        QCOMPARE(writeZipComment(path(), *readZipComment(path()), QByteArray("x")), CommentWrite::Written);
        QCOMPARE(read(), QByteArray("data") + emptyZip("x"));
        QCOMPARE(writeZipComment(path(), *readZipComment(path()), QByteArray()), CommentWrite::Written);
        QCOMPARE(read(), QByteArray("data") + emptyZip());
    }

    void unchangedIsNotWritten()
    {
        write(emptyZip("same"));
        QCOMPARE(writeZipComment(path(), *readZipComment(path()), QByteArray("same")), CommentWrite::Unchanged);
    }

    // The archive changed since its comment was read: left alone.
    void changedArchiveIsLeft()
    {
        write(emptyZip("first"));
        const ZipComment old = *readZipComment(path());
        write(QByteArray("more data") + emptyZip("other"));
        QCOMPARE(writeZipComment(path(), old, QByteArray("new")), CommentWrite::Changed);
        QCOMPARE(read(), QByteArray("more data") + emptyZip("other"));
    }

    // The record's signature in a comment could pass for the record
    // itself (here exactly): such comments are not written.
    void signatureIsNotWritten()
    {
        write(emptyZip());
        QCOMPARE(writeZipComment(path(), *readZipComment(path()), emptyZip()), CommentWrite::Failed);
        QCOMPARE(read(), emptyZip());
    }

    // At most 65535 bytes, cut between characters.
    void longCommentsAreCut()
    {
        write(emptyZip());
        const QString text = QString(65534, QLatin1Char('a')) + QStringLiteral(u"é");
        const QByteArray bytes = zipCommentBytes(text);
        QCOMPARE(bytes.size(), 65534);
        QCOMPARE(writeZipComment(path(), *readZipComment(path()), bytes), CommentWrite::Written);
        QCOMPARE(readZipComment(path())->bytes.size(), 65534);
        QCOMPARE(zipCommentBytes(QStringLiteral(u"é")), QByteArray("\xc3\xa9"));
    }

    // 7-Zip reads what was written, and the archive still tests fine.
    void sevenZipReadsIt()
    {
        const QString sevenZip = findSevenZip(QString());
        if (sevenZip.isEmpty()) {
            if (qEnvironmentVariableIsSet("CEAZIP_REQUIRE_7Z"))
                QFAIL("7-Zip is not installed, and CEAZIP_REQUIRE_7Z is set");
            QSKIP("7-Zip is not installed");
        }
        const QString file = m_dir.filePath(QStringLiteral("f.txt"));
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("content\n") == 8);
        f.close();
        const QString zip = m_dir.filePath(QStringLiteral("real.zip"));
        QCOMPARE(QProcess::execute(sevenZip, {QStringLiteral("a"), QStringLiteral("-bso0"), zip, file}), 0);
        const std::optional<ZipComment> comment = readZipComment(zip);
        QVERIFY(comment);
        QCOMPARE(writeZipComment(zip, *comment, zipCommentBytes(QStringLiteral(u"made by CeaZip ✓"))),
                 CommentWrite::Written);
        QProcess list;
        list.start(sevenZip, {QStringLiteral("l"), QStringLiteral("-slt"), zip});
        QVERIFY(list.waitForFinished(30000));
        QVERIFY2(QString::fromUtf8(list.readAllStandardOutput()).contains(QStringLiteral(u"Comment = made by CeaZip ✓")),
                 "7-Zip does not show the comment");
        QCOMPARE(QProcess::execute(sevenZip, {QStringLiteral("t"), QStringLiteral("-bso0"), zip}), 0);
    }

private:
    QString path() const { return m_dir.filePath(QStringLiteral("a.zip")); }
    void write(const QByteArray &data)
    {
        QFile file(path());
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(data), data.size());
    }
    QByteArray read() const
    {
        QFile file(path());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    QTemporaryDir m_dir;
};

QTEST_GUILESS_MAIN(TestZipComment)
#include "tst_zipcomment.moc"
