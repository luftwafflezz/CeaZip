// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/Secret
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Secret.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

class TestSecret : public QObject
{
    Q_OBJECT

private slots:
    void init() { QVERIFY(m_dir.isValid()); }

    // prepend_keyfile: base64 of the keyfile's SHA-256.
    void keyfileHashIsBase64OfSha256()
    {
        const QString path = write(QStringLiteral("key"), "abc");
        QCOMPARE(keyfileHash(path), std::optional<QString>(QStringLiteral(
                                        "ungWv48Bz+pBQUDeXa4iI7ADYaOWF3qctBD/YfIAFa0=")));
    }

    void emptyKeyfilesHashToo()
    {
        const QString path = write(QStringLiteral("empty"), QByteArray());
        QCOMPARE(keyfileHash(path), std::optional<QString>(QStringLiteral(
                                        "47DEQpj8HBSa+/TImW+5JCeuQeRkm5NMpJWZG3hSuFU=")));
    }

    void missingKeyfilesHaveNoHash()
    {
        QCOMPARE(keyfileHash(m_dir.filePath(QStringLiteral("none"))), std::nullopt);
        QCOMPARE(keyfileHash(m_dir.path()), std::nullopt); // A folder.
    }

    // PeaZip reads 32767 bytes at a time until it is past 100 MiB:
    // 3201 reads, 104887167 bytes; the rest is not hashed.
    void onlyTheFirstHundredMegabytesCount()
    {
        const QString path = m_dir.filePath(QStringLiteral("big"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.resize(104887167));
        file.close();
        const std::optional<QString> exact = keyfileHash(path);
        QVERIFY(exact);
        QVERIFY(file.open(QIODevice::Append));
        file.write("x");
        file.close();
        QCOMPARE(keyfileHash(path), exact);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.resize(104887166));
        file.close();
        QVERIFY(keyfileHash(path) != exact);
    }

    void makeSecretHashesTheKeyfile()
    {
        const QString path = write(QStringLiteral("key"), "abc");
        const std::optional<Secret> secret = makeSecret(QStringLiteral("pw"), path);
        QVERIFY(secret);
        QCOMPARE(secret->password, QStringLiteral("pw"));
        QCOMPARE(secret->keyfile, path);
        QCOMPARE(secret->combined(), QStringLiteral("ungWv48Bz+pBQUDeXa4iI7ADYaOWF3qctBD/YfIAFa0=pw"));
        QVERIFY(!secret->isEmpty());
    }

    void withoutKeyfileTheSecretIsThePassword()
    {
        const std::optional<Secret> secret = makeSecret(QStringLiteral("pw"), QString());
        QVERIFY(secret);
        QCOMPARE(secret->combined(), QStringLiteral("pw"));
        QVERIFY(makeSecret(QString(), QString())->isEmpty());
        QVERIFY(!makeSecret(QString(), write(QStringLiteral("key"), "abc"))->isEmpty());
    }

    // PeaZip sends "default" as the password of a PEA archive made with
    // a keyfile only (peach.pas, pea.pas).
    void peaPasswordWithAKeyfileOnly()
    {
        const QString key = write(QStringLiteral("key"), "abc");
        QCOMPARE(makeSecret(QString(), key)->peaPassword(), QStringLiteral("default"));
        QCOMPARE(makeSecret(QStringLiteral("pw"), key)->peaPassword(), QStringLiteral("pw"));
        QCOMPARE(makeSecret(QStringLiteral("pw"), QString())->peaPassword(), QStringLiteral("pw"));
        QCOMPARE(makeSecret(QString(), QString())->peaPassword(), QString());
    }

    // Kept absolute: a relative one would depend on the folder a task
    // runs in, and "nokeyfile" would read as no keyfile to ceazip-pea.
    void keyfilePathsAreAbsolute()
    {
        write(QStringLiteral("nokeyfile"), "abc");
        const QString previous = QDir::currentPath();
        QVERIFY(QDir::setCurrent(m_dir.path()));
        const std::optional<Secret> secret = makeSecret(QStringLiteral("pw"), QStringLiteral("nokeyfile"));
        QDir::setCurrent(previous);
        QVERIFY(secret);
        QCOMPARE(secret->keyfile, m_dir.filePath(QStringLiteral("nokeyfile")));
    }

    void unreadableKeyfilesMakeNoSecret()
    {
        QCOMPARE(makeSecret(QStringLiteral("pw"), m_dir.filePath(QStringLiteral("none"))), std::nullopt);
    }

private:
    QString write(const QString &name, const QByteArray &data)
    {
        const QString path = m_dir.filePath(name);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            qFatal("cannot write %s", qPrintable(path));
        return path;
    }

    QTemporaryDir m_dir;
};

QTEST_GUILESS_MAIN(TestSecret)
#include "tst_secret.moc"
