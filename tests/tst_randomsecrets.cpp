// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/RandomSecrets
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/RandomSecrets.h"

#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

class TestRandomSecrets : public QObject
{
    Q_OBJECT

private slots:
    // gen_pw: letters and digits only, or every printable character but
    // the space and quotes.
    void passwordCharacters()
    {
        const QString plain = randomPassword(5000, PasswordCharacters::LettersAndDigits);
        QCOMPARE(plain.size(), 5000);
        QSet<QChar> seen;
        for (QChar c : plain) {
            QVERIFY2((c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || (c >= u'0' && c <= u'9'), qPrintable(QString(c)));
            seen.insert(c);
        }
        // All 62 turn up: none left out by the drawing.
        QCOMPARE(seen.size(), 62);

        const QString symbols = randomPassword(9000, PasswordCharacters::Printable);
        seen.clear();
        for (QChar c : symbols) {
            QVERIFY(c.unicode() > 32 && c.unicode() < 127);
            QVERIFY(c != u'"' && c != u'\'');
            seen.insert(c);
        }
        QCOMPARE(seen.size(), 92);
    }

    void passwordsDiffer()
    {
        QVERIFY(randomPassword(16, PasswordCharacters::LettersAndDigits)
                != randomPassword(16, PasswordCharacters::LettersAndDigits));
        QCOMPARE(randomPassword(0, PasswordCharacters::Printable), QString());
    }

    // A keyfile: 256 random bytes (2048 bits), for its owner only.
    void keyfile()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath(QStringLiteral("a.key"));
        const QString b = dir.filePath(QStringLiteral("b.key"));
        QString error;
        QVERIFY2(writeKeyfile(a, &error), qPrintable(error));
        QVERIFY(writeKeyfile(b, &error));
        QFile fa(a), fb(b);
        QVERIFY(fa.open(QIODevice::ReadOnly) && fb.open(QIODevice::ReadOnly));
        const QByteArray bytesA = fa.readAll();
        QCOMPARE(bytesA.size(), 256);
        QVERIFY(bytesA != fb.readAll());
        QCOMPARE(QFileInfo(a).permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther),
                 QFile::Permissions());
        // Into a folder that is not there: an error, no crash.
        // Over a file anyone could read: owner only too.
        const QString old = dir.filePath(QStringLiteral("old.key"));
        QFile oldFile(old);
        QVERIFY(oldFile.open(QIODevice::WriteOnly) && oldFile.write("x") == 1);
        oldFile.close();
        QVERIFY(QFile::setPermissions(old, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther));
        QVERIFY(writeKeyfile(old, &error));
        QCOMPARE(QFileInfo(old).size(), 256);
        QCOMPARE(QFileInfo(old).permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
        QVERIFY(!writeKeyfile(dir.filePath(QStringLiteral("no/such.key")), &error));
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestRandomSecrets)
#include "tst_randomsecrets.moc"
