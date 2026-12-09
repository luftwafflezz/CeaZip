// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/Settings
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/PeaZipConf.h"
#include "core/Settings.h"

#include <QDateTime>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

namespace {

PeaZipConfData confWith(const QHash<QString, QString> &values)
{
    PeaZipConfData data;
    data.stop = PeaZipConfData::Stop::EndOfLayout;
    data.values = values;
    return data;
}

} // namespace

class TestSettings : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_path = m_dir->filePath(QStringLiteral("CeaZip.conf"));
    }

    void defaults()
    {
        Settings settings(m_path);
        QCOMPARE(settings.languageFile(), QStringLiteral("default.txt"));
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Skip);
        QVERIFY(!settings.peazipImported());
    }

    void isNewUntilSomethingIsSaved()
    {
        {
            Settings settings(m_path);
            QVERIFY(settings.isNew());
            settings.setOverwritePolicy(OverwritePolicy::Skip);
            QVERIFY(!settings.isNew());
            settings.sync();
        }
        QVERIFY(!Settings(m_path).isNew());
    }

    void roundTrip()
    {
        {
            Settings settings(m_path);
            settings.setLanguageFile(QStringLiteral("it.txt"));
            settings.setOverwritePolicy(OverwritePolicy::RenameExisting);
            settings.sync();
        }
        Settings settings(m_path);
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::RenameExisting);
    }

    void importMapsOverwritePolicy_data()
    {
        QTest::addColumn<QString>("extopt7z");
        QTest::addColumn<OverwritePolicy>("expected");
        // PeaZip passes 0 to 3 to 7z as -aos, -aou, -aot, -aoa.
        QTest::newRow("0 skip") << "0" << OverwritePolicy::Skip;
        QTest::newRow("1 rename extracted") << "1" << OverwritePolicy::RenameExtracted;
        QTest::newRow("2 rename existing") << "2" << OverwritePolicy::RenameExisting;
        QTest::newRow("3 overwrite") << "3" << OverwritePolicy::Overwrite;
        // 4 asks, in PeaZip's console mode; CeaZip has nothing that asks.
        QTest::newRow("4 ask") << "4" << OverwritePolicy::Skip;
        QTest::newRow("not a number") << "x" << OverwritePolicy::Skip;
        QTest::newRow("negative") << "-1" << OverwritePolicy::Skip;
    }

    void importMapsOverwritePolicy()
    {
        QFETCH(QString, extopt7z);
        QFETCH(OverwritePolicy, expected);
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("extopt7z"), extopt7z}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.overwritePolicy(), expected);
    }

    void importKeepsPolicyWhenMissing()
    {
        Settings settings(m_path);
        settings.setOverwritePolicy(OverwritePolicy::Overwrite);
        settings.importPeaZipConf(confWith({}), QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Overwrite);
    }

    void importLanguage()
    {
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("lang_file"), QStringLiteral("it.txt")}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
    }

    void importIgnoresEmptyOrPathLanguage()
    {
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("lang_file"), QString()}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("default.txt"));
        // PeaZip only stores a file name; anything with a folder is not one.
        settings.importPeaZipConf(
            confWith({{QStringLiteral("lang_file"), QStringLiteral("../../etc/passwd")}}),
            QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("default.txt"));
    }

    void importRecorded()
    {
        const QDateTime before = QDateTime::currentDateTimeUtc().addSecs(-1);
        {
            Settings settings(m_path);
            settings.importPeaZipConf(confWith({}), QStringLiteral("/p/conf.txt"));
            QVERIFY(settings.peazipImported());
            settings.sync();
        }
        Settings settings(m_path);
        QVERIFY(settings.peazipImported());
        QSettings raw(m_path, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("import/peazipConf")).toString(),
                 QStringLiteral("/p/conf.txt"));
        const QDateTime date =
            QDateTime::fromString(raw.value(QStringLiteral("import/date")).toString(), Qt::ISODate);
        QVERIFY(date.isValid());
        QVERIFY(date >= before);
    }

    void invalidPolicyIsSkip_data()
    {
        QTest::addColumn<QByteArray>("stored");
        QTest::newRow("out of range") << QByteArray("7");
        QTest::newRow("not a number") << QByteArray("abc");
    }

    void invalidPolicyIsSkip()
    {
        QFETCH(QByteArray, stored);
        QFile file(m_path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[extract]\noverwritePolicy=" + stored + "\n");
        file.close();
        Settings settings(m_path);
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Skip);
    }

    void storesPeaZipNumbers()
    {
        Settings settings(m_path);
        settings.setOverwritePolicy(OverwritePolicy::Overwrite);
        settings.sync();
        QSettings raw(m_path, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("extract/overwritePolicy")).toInt(), 3);
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_path;
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
