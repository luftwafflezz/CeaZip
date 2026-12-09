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

Q_DECLARE_METATYPE(ceazip::core::ArchiveView)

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

    void browseDefaults()
    {
        Settings settings(m_path);
        QVERIFY(settings.browsePackages());
        QCOMPARE(settings.archiveView(), ArchiveView::Browse);
    }

    void browseRoundTrip()
    {
        {
            Settings settings(m_path);
            settings.setBrowsePackages(false);
            settings.setArchiveView(ArchiveView::Flat);
            settings.sync();
        }
        Settings settings(m_path);
        QVERIFY(!settings.browsePackages());
        QCOMPARE(settings.archiveView(), ArchiveView::Flat);
        QSettings raw(m_path, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("browse/archiveView")).toString(), QStringLiteral("flat"));
    }

    void importsBrowseSettings_data()
    {
        QTest::addColumn<QString>("forcebrowse");
        QTest::addColumn<bool>("browsePackages");
        QTest::addColumn<QString>("browserstyle");
        QTest::addColumn<ArchiveView>("view");

        QTest::newRow("browse, last used browse") << "1" << true << "20" << ArchiveView::Browse;
        QTest::newRow("no packages, browser") << "0" << false << "0" << ArchiveView::Browse;
        QTest::newRow("flat") << "1" << true << "1" << ArchiveView::Flat;
        QTest::newRow("last used flat") << "0" << false << "21" << ArchiveView::Flat;
        // Values PeaZip would not write are skipped: the defaults stay.
        QTest::newRow("not valid") << "7" << true << "7" << ArchiveView::Browse;
        QTest::newRow("missing") << "" << true << "" << ArchiveView::Browse;
    }

    void importsBrowseSettings()
    {
        QFETCH(QString, forcebrowse);
        QFETCH(bool, browsePackages);
        QFETCH(QString, browserstyle);
        QFETCH(ArchiveView, view);
        QHash<QString, QString> values;
        if (!forcebrowse.isEmpty())
            values.insert(QStringLiteral("forcebrowse"), forcebrowse);
        if (!browserstyle.isEmpty())
            values.insert(QStringLiteral("browserstyle"), browserstyle);
        Settings settings(m_path);
        settings.importPeaZipConf(confWith(values), QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.browsePackages(), browsePackages);
        QCOMPARE(settings.archiveView(), view);
    }

    void importVersion()
    {
        Settings settings(m_path);
        QCOMPARE(settings.importVersion(), 0);
        settings.importPeaZipConf(confWith({}), QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.importVersion(), Settings::kImportVersion);
        QCOMPARE(Settings::kImportVersion, 2);
    }

    void olderImportGetsNewKeys()
    {
        {
            // What CeaZip wrote after importing before versions existed,
            // with the language changed since.
            QSettings raw(m_path, QSettings::IniFormat);
            raw.setValue(QStringLiteral("import/peazipConf"), QStringLiteral("/p/conf.txt"));
            raw.setValue(QStringLiteral("language/file"), QStringLiteral("de.txt"));
        }
        Settings settings(m_path);
        QCOMPARE(settings.importVersion(), 1);
        settings.importPeaZipConf(confWith({{QStringLiteral("lang_file"), QStringLiteral("it.txt")},
                                            {QStringLiteral("extopt7z"), QStringLiteral("3")},
                                            {QStringLiteral("forcebrowse"), QStringLiteral("0")}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("de.txt"));
        // Version 1 keys are not imported again, even when unset.
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Skip);
        QVERIFY(!settings.browsePackages());
        QCOMPARE(settings.importVersion(), 2);
    }

    void setValuesAreKept()
    {
        {
            QSettings raw(m_path, QSettings::IniFormat);
            raw.setValue(QStringLiteral("import/peazipConf"), QStringLiteral("/p/conf.txt"));
            raw.setValue(QStringLiteral("browse/packages"), true);
        }
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("forcebrowse"), QStringLiteral("0")}}),
                                  QStringLiteral("/p/conf.txt"));
        QVERIFY(settings.browsePackages());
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
