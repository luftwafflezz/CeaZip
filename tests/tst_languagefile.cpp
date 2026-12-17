// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/LanguageFile
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// The files in data/lang are written for these tests in PeaZip's language
// file format; they are not PeaZip translations.

#include "core/DefaultTexts.h"
#include "core/LanguageFile.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

namespace {

const QString kFirst = QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/first");
const QString kSecond = QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/second");

QString minimalFile(const QString &declaration = QStringLiteral("=== PeaZip language file ==="))
{
    return declaration
        + QStringLiteral("\nMini\n11.5\nTranslated by: t\nLast rev. by: t\nLast rev.: 1\n\n"
                         "=== PeaZip text group ===\n\ntxt_a: A\n=== end PeaZip text group ===\n");
}

} // namespace

class TestLanguageFile : public QObject
{
    Q_OBJECT

private slots:
    void shippedFilesParse_data()
    {
        QTest::addColumn<QString>("path");
        const QDir lang(QStringLiteral(CEAZIP_LANG_DIR));
        const QStringList files = lang.entryList({QStringLiteral("*.txt")}, QDir::Files, QDir::Name);
        QVERIFY(files.size() >= 50);
        for (const QString &file : files)
            QTest::newRow(qPrintable(file)) << lang.filePath(file);
    }

    void shippedFilesParse()
    {
        QFETCH(QString, path);
        const std::optional<LanguageFile> file = readLanguageFile(path);
        QVERIFY(file);
        QVERIFY(!file->languageName.isEmpty());
        // Each translator's credit is kept.
        QVERIFY(!file->translators.isEmpty());
        QVERIFY(file->texts.size() > 100);
    }

    void header()
    {
        const auto file = readLanguageFile(kFirst + QStringLiteral("/xx.txt"));
        QVERIFY(file);
        QCOMPARE(file->languageName, QStringLiteral("Testish"));
        QCOMPARE(file->version, QStringLiteral("11.5"));
        QCOMPARE(file->translators, QStringLiteral("Translated by: CeaZip tests"));
        QCOMPARE(file->lastRevisedBy, QStringLiteral("Last rev. by: CeaZip tests"));
        QCOMPARE(file->lastRevision, QStringLiteral("Last rev.: 20261209"));
    }

    void textsByGroup()
    {
        const auto file = readLanguageFile(kFirst + QStringLiteral("/xx.txt"));
        QVERIFY(file);
        QCOMPARE(file->text(u"txt_11_0_good"), QStringLiteral("Goodish"));
        QCOMPARE(file->text(u"txt_done"), QStringLiteral("Doneish"));
        QCOMPARE(file->text(u"txt_done", kTaskWindowGroup), QStringLiteral("Doneish:"));
        QCOMPARE(file->text(u"txt_6_5_abort", kTaskWindowGroup), QStringLiteral("Abortish"));
        QVERIFY(file->text(u"txt_6_5_abort").isEmpty());
    }

    void valueAfterFirstColonSpace()
    {
        const auto file = readLanguageFile(kFirst + QStringLiteral("/xx.txt"));
        QVERIFY(file);
        QCOMPARE(file->text(u"txt_ratio"), QStringLiteral("Ratio: high"));
    }

    void emptyValueIsPresent()
    {
        const auto file = readLanguageFile(kFirst + QStringLiteral("/xx.txt"));
        QVERIFY(file);
        QVERIFY(file->contains(u"txt_empty"));
        QVERIFY(file->text(u"txt_empty").isEmpty());
        QVERIFY(!file->contains(u"txt_no_such_key"));
    }

    void aboutText()
    {
        const auto file = readLanguageFile(kFirst + QStringLiteral("/xx.txt"));
        QVERIFY(file);
        QCOMPARE(file->aboutText,
                 QStringLiteral("About Testish, line 1\nAbout Testish, line 2"));
    }

    void plainUtf8WithoutBom()
    {
        const auto file = readLanguageFile(kSecond + QStringLiteral("/yy.txt"));
        QVERIFY(file);
        QCOMPARE(file->languageName, QStringLiteral("Otherish"));
        QCOMPARE(file->text(u"txt_11_0_good"), QStringLiteral("Goodother"));
        QVERIFY(file->aboutText.isEmpty());
    }

    void acceptsTwoEqualsDeclaration()
    {
        // load_texts accepts this misspelling too.
        QVERIFY(parseLanguageFile(minimalFile(QStringLiteral("== PeaZip language file ==="))));
    }

    void rejectsWrongDeclaration()
    {
        QVERIFY(!parseLanguageFile(minimalFile(QStringLiteral("=== Some other file ==="))));
        QVERIFY(!readLanguageFile(kSecond + QStringLiteral("/bad.txt")));
    }

    void rejectsTruncatedHeader()
    {
        QVERIFY(!parseLanguageFile(QStringLiteral("=== PeaZip language file ===\nMini\n11.5\n")));
        // The text group must follow the header, as valorize_headers checks.
        QString noGroup = minimalFile();
        noGroup.replace(QStringLiteral("=== PeaZip text group ==="), QStringLiteral("whatever"));
        QVERIFY(!parseLanguageFile(noGroup));
    }

    void rejectsMissingFile()
    {
        QVERIFY(!readLanguageFile(QStringLiteral("/nonexistent/xx.txt")));
    }

    void findFirstFolderWins()
    {
        const QList<LanguageFileInfo> files = findLanguageFiles({kFirst, kSecond});
        QCOMPARE(files.size(), 2);
        // Sorted by language name.
        QCOMPARE(files[0].languageName, QStringLiteral("Otherish"));
        QCOMPARE(files[0].fileName, QStringLiteral("yy.txt"));
        QCOMPARE(files[1].languageName, QStringLiteral("Testish"));
        QCOMPARE(files[1].fileName, QStringLiteral("xx.txt"));
        QCOMPARE(files[1].path, QDir(kFirst).filePath(QStringLiteral("xx.txt")));
    }

    // Review finding: fr.txt and fr_alt.txt both showed as "Français";
    // the same name shows its file too.
    void sameNamesShowTheirFiles()
    {
        QTemporaryDir dir;
        for (const char *name : {"fr.txt", "fr_alt.txt"}) {
            QFile file(dir.filePath(QLatin1String(name)));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QFile sample(kFirst + QStringLiteral("/xx.txt"));
            QVERIFY(sample.open(QIODevice::ReadOnly));
            file.write(sample.readAll().replace("Testish", "Fran\xc3\xa7" "ais"));
        }
        const QList<LanguageFileInfo> files = findLanguageFiles({dir.path()});
        QCOMPARE(files.size(), 2);
        QStringList names{files[0].languageName, files[1].languageName};
        names.sort();
        QCOMPARE(names, (QStringList{QStringLiteral("Français (fr.txt)"), QStringLiteral("Français (fr_alt.txt)")}));
    }

    // Review finding: the shipped pt-br.txt called itself "English".
    void shippedNamesAreTheirLanguages()
    {
        const std::optional<LanguageFile> file =
            readLanguageFile(QStringLiteral(CEAZIP_LANG_DIR "/pt-br.txt"));
        QVERIFY(file);
        QVERIFY2(file->languageName.contains(QStringLiteral("Portugu")), qPrintable(file->languageName));
    }

    // Review finding: CREDITS.md still listed pt-br.txt as "English" and
    // said every file was unchanged. Each row names its file's language,
    // and the files CeaZip changed are listed with the date.
    void creditsMatchShippedFiles()
    {
        QFile credits(QStringLiteral(CEAZIP_LANG_DIR "/CREDITS.md"));
        QVERIFY(credits.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString text = QString::fromUtf8(credits.readAll());
        QHash<QString, QString> listed;
        for (const QString &line : text.split(QLatin1Char('\n'))) {
            const QStringList cells = line.split(QLatin1Char('|'));
            if (cells.size() == 5 && cells[1].trimmed().startsWith(QLatin1Char('`')))
                listed.insert(cells[1].trimmed().remove(QLatin1Char('`')), cells[2].trimmed());
        }
        const QDir lang(QStringLiteral(CEAZIP_LANG_DIR));
        const QStringList files = lang.entryList({QStringLiteral("*.txt")}, QDir::Files, QDir::Name);
        QCOMPARE(listed.size(), files.size());
        for (const QString &name : files) {
            const std::optional<LanguageFile> file = readLanguageFile(lang.filePath(name));
            QVERIFY(file);
            QString expected = file->languageName.trimmed();
            expected.replace(QLatin1Char('|'), QLatin1Char('/'));
            QCOMPARE(listed.value(name), expected);
        }
        const qsizetype changes = text.indexOf(QStringLiteral("## Changed by CeaZip"));
        QVERIFY(changes > 0);
        const QString changed = text.mid(changes);
        QVERIFY(changed.contains(QStringLiteral("`pt-br.txt`")));
        QVERIFY(changed.contains(QStringLiteral("2026-12-17")));
    }

    // default.txt is also "English" but is not shown, so en.txt keeps its
    // plain name.
    void englishStaysPlainBesideDefault()
    {
        const QList<LanguageFileInfo> files = findLanguageFiles({QStringLiteral(CEAZIP_LANG_DIR)});
        bool sawDefault = false;
        bool sawEnglish = false;
        for (const LanguageFileInfo &info : files) {
            if (info.fileName == QStringLiteral("default.txt"))
                sawDefault = true;
            if (info.fileName == QStringLiteral("en.txt")) {
                sawEnglish = true;
                QCOMPARE(info.languageName, QStringLiteral("English"));
            }
        }
        QVERIFY(sawDefault);
        QVERIFY(sawEnglish);
    }

    void findSkipsInvalidAndMissingFolders()
    {
        const QList<LanguageFileInfo> files =
            findLanguageFiles({QStringLiteral("/nonexistent"), kSecond});
        QStringList names;
        for (const LanguageFileInfo &info : files)
            names << info.fileName;
        // By language name: "Otherish" (yy.txt), then "Shadowed" (xx.txt).
        QCOMPARE(names, (QStringList{QStringLiteral("yy.txt"), QStringLiteral("xx.txt")}));
    }

    void folders()
    {
        QTemporaryDir dir;
        const QByteArray saved = qgetenv("XDG_DATA_HOME");
        qputenv("XDG_DATA_HOME", QFile::encodeName(dir.path()));
        const QStringList list = languageFolders();
        if (saved.isEmpty())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", saved);
        QCOMPARE(list.value(0), dir.path() + QStringLiteral("/CeaZip/lang"));
        QVERIFY(list.contains(QStringLiteral("/usr/share/ceazip/lang")));
        QVERIFY(list.contains(QStringLiteral("/usr/share/peazip/lang")));
        QVERIFY(list.contains(QStringLiteral("/usr/lib/peazip/res/share/lang")));
        QVERIFY(list.contains(QStringLiteral("/opt/peazip/res/share/lang")));
        // CeaZip's own folders come before PeaZip's.
        QVERIFY(list.indexOf(QStringLiteral("/usr/share/ceazip/lang"))
                < list.indexOf(QStringLiteral("/usr/share/peazip/lang")));
    }
};

QTEST_GUILESS_MAIN(TestLanguageFile)
#include "tst_languagefile.moc"
