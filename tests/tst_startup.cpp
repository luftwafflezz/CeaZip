// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/Startup
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/PeaZipTranslator.h"
#include "app/Startup.h"

#include "core/PeaZipConfSchema.h"
#include "core/Settings.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip;

namespace {

const QString kFirst = QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/first");
const QString kSecond = QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/second");

// The start of a PeaZip conf.txt: the theme block and the language.
void writePeaZipConf(const QString &path, const QString &language)
{
    QStringList lines;
    for (std::size_t i = 0; i < core::peazipConfThemeNames().size(); ++i)
        lines << QStringLiteral("x");
    lines << QStringLiteral("[language]") << language;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        qFatal("cannot write %s", qPrintable(path));
    file.write(lines.join(QLatin1Char('\n')).toUtf8() + '\n');
}

} // namespace

class TestStartup : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_settingsPath = m_dir->filePath(QStringLiteral("CeaZip.conf"));
        m_confPath = m_dir->filePath(QStringLiteral("conf.txt"));
    }

    void importsOnce()
    {
        writePeaZipConf(m_confPath, QStringLiteral("it.txt"));
        core::Settings settings(m_settingsPath);
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
        QVERIFY(settings.peazipImported());

        // A later change in PeaZip is not imported again.
        writePeaZipConf(m_confPath, QStringLiteral("fr.txt"));
        QVERIFY(!app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
    }

    void existingValuesAreKept()
    {
        // Settings saved before PeaZip was found: the import runs, but keeps
        // what is set.
        writePeaZipConf(m_confPath, QStringLiteral("it.txt"));
        core::Settings settings(m_settingsPath);
        settings.setLanguageFile(QStringLiteral("de.txt"));
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("de.txt"));
        QCOMPARE(settings.importVersion(), core::Settings::kImportVersion);
    }

    void currentVersionImportsNothing()
    {
        writePeaZipConf(m_confPath, QStringLiteral("it.txt"));
        core::Settings settings(m_settingsPath);
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        settings.setLanguageFile(QStringLiteral("de.txt"));
        QVERIFY(!app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("de.txt"));
    }

    void noConfNoImport()
    {
        core::Settings settings(m_settingsPath);
        QVERIFY(!app::importPeaZipSettings(settings, QString()));
        QVERIFY(!settings.peazipImported());
    }

    void unreadableConfNoImport()
    {
        core::Settings settings(m_settingsPath);
        QVERIFY(!app::importPeaZipSettings(settings, m_dir->filePath(QStringLiteral("none.txt"))));
        QVERIFY(!settings.peazipImported());
    }

    void englishNeedsNoTranslator()
    {
        QVERIFY(!app::translatorFor(QStringLiteral("default.txt"), {kFirst}));
    }

    void findsLanguageInFolders()
    {
        const auto translator =
            app::translatorFor(QStringLiteral("xx.txt"), {QStringLiteral("/nonexistent"), kFirst});
        QVERIFY(translator);
        QCOMPARE(translator->translate("x", "Good"), QStringLiteral("Goodish"));
    }

    void firstFolderWins()
    {
        // second/xx.txt is a different language with the same file name.
        const auto translator = app::translatorFor(QStringLiteral("xx.txt"), {kFirst, kSecond});
        QVERIFY(translator);
        QCOMPARE(translator->translate("x", "Good"), QStringLiteral("Goodish"));
    }

    void missingLanguageFallsBackToEnglish()
    {
        QVERIFY(!app::translatorFor(QStringLiteral("zz.txt"), {kFirst, kSecond}));
        QVERIFY(!app::translatorFor(QStringLiteral("bad.txt"), {kSecond}));
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_settingsPath;
    QString m_confPath;
};

QTEST_GUILESS_MAIN(TestStartup)
#include "tst_startup.moc"
