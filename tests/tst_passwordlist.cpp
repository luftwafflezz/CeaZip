// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for pea/PasswordList (PeaZip's password manager file)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/PasswordList.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <botan/aead.h>
#include <botan/pwdhash.h>

using namespace ceazip::pea;

namespace {

// PeaZip's pm file made without CeaZip's cipher code: the FCA header
// (0xFC, 0xA5, 12-byte salt, 2-byte verifier), then the text encrypted
// with AES-256/EAX, then the 16-byte tag. PBKDF2-Whirlpool, 1000 rounds,
// gives the key, the nonce and the verifier (fcaes256's FCA_EAX256_init).
QByteArray referenceFile(const QByteArray &master, const QByteArray &salt, const QByteArray &text)
{
    auto family = Botan::PasswordHashFamily::create_or_throw("PBKDF2(Whirlpool)");
    auto pbkdf2 = family->from_params(1000);
    std::vector<uint8_t> xkey(66);
    pbkdf2->derive_key(xkey.data(), xkey.size(), master.constData(), size_t(master.size()),
                       reinterpret_cast<const uint8_t *>(salt.constData()), size_t(salt.size()));
    auto eax = Botan::AEAD_Mode::create_or_throw("AES-256/EAX", Botan::Cipher_Dir::Encryption);
    eax->set_key(xkey.data(), 32);
    eax->start(xkey.data() + 32, 32);
    Botan::secure_vector<uint8_t> data(text.begin(), text.end());
    eax->finish(data);
    QByteArray file;
    file += char(0xFC);
    file += char(0xA5);
    file += salt;
    file += char(xkey[64]);
    file += char(xkey[65]);
    file += QByteArray(reinterpret_cast<const char *>(data.data()), qsizetype(data.size()));
    return file;
}

QByteArray decryptReference(const QByteArray &master, const QByteArray &file)
{
    const QByteArray salt = file.mid(2, 12);
    auto family = Botan::PasswordHashFamily::create_or_throw("PBKDF2(Whirlpool)");
    auto pbkdf2 = family->from_params(1000);
    std::vector<uint8_t> xkey(66);
    pbkdf2->derive_key(xkey.data(), xkey.size(), master.constData(), size_t(master.size()),
                       reinterpret_cast<const uint8_t *>(salt.constData()), size_t(salt.size()));
    if (quint8(file.at(14)) != xkey[64] || quint8(file.at(15)) != xkey[65])
        return "wrong verifier";
    auto eax = Botan::AEAD_Mode::create_or_throw("AES-256/EAX", Botan::Cipher_Dir::Decryption);
    eax->set_key(xkey.data(), 32);
    eax->start(xkey.data() + 32, 32);
    Botan::secure_vector<uint8_t> data(file.begin() + 16, file.end());
    eax->finish(data); // Throws on a wrong tag.
    return QByteArray(reinterpret_cast<const char *>(data.data()), qsizetype(data.size()));
}

const QByteArray kSalt = QByteArray::fromHex("0102030405060708090a0b0c");

} // namespace

class TestPasswordList : public QObject
{
    Q_OBJECT

private slots:
    void init() { QVERIFY(m_dir.isValid()); }

    // savepm's text: password and description lines, then three empty
    // ones, each ending in CR LF.
    void readsPeaZipsFile()
    {
        const QByteArray text = "first pw\r\nmy mail\r\n\r\n\r\n\r\nsecond\r\n\r\n\r\n\r\n\r\n";
        write(referenceFile("master", kSalt, text));
        const PasswordListResult result = readPasswordList(path(), QStringLiteral("master"));
        QCOMPARE(result.status, PasswordListStatus::Ok);
        QCOMPARE(result.entries, (QList<PasswordEntry>{{QStringLiteral("first pw"), QStringLiteral("my mail")},
                                                       {QStringLiteral("second"), QString()}}));
    }

    void namesAreUtf8()
    {
        write(referenceFile("master", kSalt, "p\xc3\xa4ss\r\nn\xc3\xb6te\r\n\r\n\r\n\r\n"));
        const PasswordListResult result = readPasswordList(path(), QStringLiteral("master"));
        QCOMPARE(result.entries.value(0).password, QStringLiteral(u"päss"));
        QCOMPARE(result.entries.value(0).description, QStringLiteral(u"nöte"));
    }

    // loadpm stops at the first empty password line.
    void stopsAtAnEmptyPassword()
    {
        write(referenceFile("master", kSalt, "a\r\nx\r\n\r\n\r\n\r\n\r\nb\r\n\r\n\r\n\r\nc\r\n"));
        QCOMPARE(readPasswordList(path(), QStringLiteral("master")).entries,
                 (QList<PasswordEntry>{{QStringLiteral("a"), QStringLiteral("x")}}));
    }

    void emptyList()
    {
        write(referenceFile("master", kSalt, QByteArray()));
        const PasswordListResult result = readPasswordList(path(), QStringLiteral("master"));
        QCOMPARE(result.status, PasswordListStatus::Ok);
        QVERIFY(result.entries.isEmpty());
    }

    void wrongMasterPassword()
    {
        write(referenceFile("master", kSalt, "a\r\n\r\n\r\n\r\n\r\n"));
        const PasswordListResult result = readPasswordList(path(), QStringLiteral("other"));
        QCOMPARE(result.status, PasswordListStatus::WrongPassword);
        QVERIFY(result.entries.isEmpty());
    }

    // About one wrong password in 65536 passes the 2-byte verifier (here
    // "wrong92612"); what it decrypts is not UTF-8 text: a wrong
    // password, not a damaged list that could be written anew.
    void wrongPasswordPastTheVerifier()
    {
        const QString fixture = QStringLiteral(CEAZIP_TEST_DATA_DIR "/pm/collision");
        const PasswordListResult right = readPasswordList(fixture, QStringLiteral("correct horse"));
        QCOMPARE(right.status, PasswordListStatus::Ok);
        QCOMPARE(right.entries.size(), 2);
        const PasswordListResult wrong = readPasswordList(fixture, QStringLiteral("wrong92612"));
        QCOMPARE(wrong.status, PasswordListStatus::WrongPassword);
        QVERIFY(wrong.entries.isEmpty());
    }

    void missingFile()
    {
        QCOMPARE(readPasswordList(m_dir.filePath(QStringLiteral("none")), QStringLiteral("master")).status,
                 PasswordListStatus::Missing);
    }

    void notAList()
    {
        write(QByteArray(40, 'x'));
        QCOMPARE(readPasswordList(path(), QStringLiteral("master")).status, PasswordListStatus::NotAList);
        write("\xFC\xA5");
        QCOMPARE(readPasswordList(path(), QStringLiteral("master")).status, PasswordListStatus::NotAList);
        // Compressed (flag bit 1), or 128-bit keys (bit 2 clear): not
        // PeaZip's list.
        QByteArray file = referenceFile("master", kSalt, "a\r\n\r\n\r\n\r\n\r\n");
        file[1] = char(0xA7);
        write(file);
        QCOMPARE(readPasswordList(path(), QStringLiteral("master")).status, PasswordListStatus::NotAList);
        file[1] = char(0xA1);
        write(file);
        QCOMPARE(readPasswordList(path(), QStringLiteral("master")).status, PasswordListStatus::NotAList);
    }

    // A changed byte: the tag says so; PeaZip still shows what it read.
    void damagedList()
    {
        QByteArray file = referenceFile("master", kSalt, "abc\r\nd\r\n\r\n\r\n\r\n");
        file[16] = char(file.at(16) ^ 0x01);
        write(file);
        const PasswordListResult result = readPasswordList(path(), QStringLiteral("master"));
        QCOMPARE(result.status, PasswordListStatus::Damaged);
        QCOMPARE(result.entries.size(), 1);
        QCOMPARE(result.entries.first().description, QStringLiteral("d"));
    }

    void writesWhatPeaZipReads()
    {
        write("an older, world-readable file"); // Its permissions are not kept.
        const QList<PasswordEntry> entries{{QStringLiteral("one"), QStringLiteral("first")},
                                           {QStringLiteral(u"twö"), QString()}};
        QVERIFY(writePasswordList(path(), QStringLiteral("master"), entries));
        QFile file(path());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray bytes = file.readAll();
        QCOMPARE(quint8(bytes.at(0)), quint8(0xFC));
        QCOMPARE(quint8(bytes.at(1)), quint8(0xA5));
        QCOMPARE(decryptReference("master", bytes),
                 QByteArray("one\r\nfirst\r\n\r\n\r\n\r\ntw\xc3\xb6\r\n\r\n\r\n\r\n\r\n"));
        // Only its owner can read it.
        QCOMPARE(file.permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
        QCOMPARE(readPasswordList(path(), QStringLiteral("master")).entries, entries);
    }

    // A new salt each time, from the system's secure source (PeaZip
    // derives it from the machine; it reads any).
    void saltsDiffer()
    {
        QVERIFY(writePasswordList(path(), QStringLiteral("master"), {}));
        const QByteArray first = read();
        QVERIFY(writePasswordList(path(), QStringLiteral("master"), {}));
        QVERIFY(first.mid(2, 12) != read().mid(2, 12));
    }

    // Line breaks cannot be kept in the file's lines; empty passwords
    // would end the list.
    void linesAreKeptWhole()
    {
        QVERIFY(writePasswordList(path(), QStringLiteral("master"),
                                  {{QStringLiteral("a\r\nb"), QStringLiteral("c\nd")},
                                   {QString(), QStringLiteral("dropped")},
                                   {QStringLiteral("e"), QString()}}));
        QCOMPARE(readPasswordList(path(), QStringLiteral("master")).entries,
                 (QList<PasswordEntry>{{QStringLiteral("a b"), QStringLiteral("c d")}, {QStringLiteral("e"), QString()}}));
    }

    // FCA_EAX256_initS takes a Str255: the master password is cut to 255
    // bytes.
    void masterPasswordIsCutTo255Bytes()
    {
        const QByteArray longMaster(300, 'm');
        write(referenceFile(longMaster.left(255), kSalt, "a\r\n\r\n\r\n\r\n\r\n"));
        QCOMPARE(readPasswordList(path(), QString::fromLatin1(longMaster)).status, PasswordListStatus::Ok);
    }

    // The folder is made, for the owner only.
    void makesTheFolder()
    {
        const QString list = m_dir.filePath(QStringLiteral("new/pm"));
        QVERIFY(writePasswordList(list, QStringLiteral("m"), {}));
        QCOMPARE(QFileInfo(m_dir.filePath(QStringLiteral("new"))).permissions()
                     & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::ExeGroup | QFileDevice::ExeOther),
                 QFileDevice::Permissions());
        QCOMPARE(readPasswordList(list, QStringLiteral("m")).status, PasswordListStatus::Ok);
    }

    // A link to the list (to PeaZip's, to a synced folder) stays a link:
    // the file it points to gets the list.
    void writesThroughALink()
    {
        const QString target = m_dir.filePath(QStringLiteral("elsewhere"));
        QVERIFY(writePasswordList(target, QStringLiteral("m"), {}));
        QFile::remove(path());
        QVERIFY(QFile::link(target, path()));
        QVERIFY(writePasswordList(path(), QStringLiteral("m"), {{QStringLiteral("a"), QString()}}));
        QVERIFY(QFileInfo(path()).isSymLink());
        QCOMPARE(readPasswordList(target, QStringLiteral("m")).entries.size(), 1);
    }

private:
    QString path() const { return m_dir.filePath(QStringLiteral("pm")); }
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

QTEST_GUILESS_MAIN(TestPasswordList)
#include "tst_passwordlist.moc"
