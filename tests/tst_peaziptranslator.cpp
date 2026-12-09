// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/PeaZipTranslator
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/PeaZipTranslator.h"

#include "core/LanguageFile.h"

#include <QCoreApplication>
#include <QTest>

using namespace ceazip;
using app::PeaZipTranslator;

namespace {

using EnglishList = QList<std::pair<QString, QString>>;

const EnglishList kEnglish = {
    {QStringLiteral("PeaZip/txt_good"), QStringLiteral("Good")},
    {QStringLiteral("PeaZip/txt_extto"), QStringLiteral("Extract to...")},
    {QStringLiteral("PeaZip/txt_name"), QStringLiteral("Name")},
    {QStringLiteral("PeaZip/txt_open"), QStringLiteral("Open")},
    {QStringLiteral("PeaZip/txt_abort"), QStringLiteral("Abort")},
    {QStringLiteral("PeaLauncher/txt_abort"), QStringLiteral("Abort")},
    {QStringLiteral("PeaZip/txt_untranslated"), QStringLiteral("Untranslated")},
    {QStringLiteral("PeaZip/txt_size"), QStringLiteral("Size")},
};

const QHash<QString, QString> kTranslated = {
    {QStringLiteral("PeaZip/txt_good"), QStringLiteral("Buono")},
    {QStringLiteral("PeaZip/txt_extto"), QStringLiteral("Estrai in...")},
    {QStringLiteral("PeaZip/txt_name"), QStringLiteral("Nome")},
    {QStringLiteral("PeaZip/txt_open"), QStringLiteral("Apri")},
    {QStringLiteral("PeaZip/txt_abort"), QStringLiteral("Interrompi")},
    {QStringLiteral("PeaLauncher/txt_abort"), QStringLiteral("Annulla")},
    {QStringLiteral("PeaZip/txt_size"), QString()},
};

QString trWith(const PeaZipTranslator &translator, const char *source)
{
    return translator.translate("Context", source, nullptr, -1);
}

} // namespace

class TestPeaZipTranslator : public QObject
{
    Q_OBJECT

private slots:
    void exactMatch()
    {
        const PeaZipTranslator t(kEnglish, kTranslated);
        QCOMPARE(trWith(t, "Good"), QStringLiteral("Buono"));
        QCOMPARE(trWith(t, "Extract to..."), QStringLiteral("Estrai in..."));
    }

    void mnemonicStripped()
    {
        const PeaZipTranslator t(kEnglish, kTranslated);
        QCOMPARE(trWith(t, "&Open"), QStringLiteral("Apri"));
        QCOMPARE(trWith(t, "&Extract to..."), QStringLiteral("Estrai in..."));
    }

    void ellipsisKept()
    {
        const PeaZipTranslator t(kEnglish, kTranslated);
        // CeaZip's "Open..." against PeaZip's "Open".
        QCOMPARE(trWith(t, "&Open..."), QStringLiteral("Apri..."));
        // CeaZip's "Extract to" against PeaZip's "Extract to...".
        QCOMPARE(trWith(t, "Extract to"), QStringLiteral("Estrai in"));
    }

    void colonKept()
    {
        const PeaZipTranslator t(kEnglish, kTranslated);
        QCOMPARE(trWith(t, "Name:"), QStringLiteral("Nome:"));
    }

    void noMatchIsEmpty()
    {
        const PeaZipTranslator t(kEnglish, kTranslated);
        QVERIFY(trWith(t, "Something CeaZip says").isEmpty());
        QVERIFY(trWith(t, "").isEmpty());
        QVERIFY(trWith(t, "...").isEmpty());
    }

    void untranslatedKeyIsEmpty()
    {
        const PeaZipTranslator t(kEnglish, kTranslated);
        // Missing from the language file, or present but empty: Qt shows
        // the English.
        QVERIFY(trWith(t, "Untranslated").isEmpty());
        QVERIFY(trWith(t, "Size").isEmpty());
    }

    void sharedEnglishFirstKeyWins()
    {
        const PeaZipTranslator t(kEnglish, kTranslated);
        QCOMPARE(trWith(t, "Abort"), QStringLiteral("Interrompi"));
    }

    void emptyTranslator()
    {
        const PeaZipTranslator t(kEnglish, {});
        QVERIFY(t.isEmpty());
        QVERIFY(!PeaZipTranslator(kEnglish, kTranslated).isEmpty());
    }

    void fromLanguageFileUsesPeaZipEnglish()
    {
        const auto file =
            core::readLanguageFile(QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/first/xx.txt"));
        QVERIFY(file);
        const auto t = PeaZipTranslator::fromLanguageFile(*file);
        QVERIFY(t);
        // txt_11_0_good is "Good" in PeaZip's built-in English.
        QCOMPARE(trWith(*t, "Good"), QStringLiteral("Goodish"));
    }

    void installedTranslatorTranslatesTr()
    {
        PeaZipTranslator t(kEnglish, kTranslated);
        QVERIFY(QCoreApplication::installTranslator(&t));
        QCOMPARE(QCoreApplication::translate("ceazip::app::MainWindow", "&Open..."),
                 QStringLiteral("Apri..."));
        QCOMPARE(QCoreApplication::translate("ceazip::app::MainWindow", "Not PeaZip's"),
                 QStringLiteral("Not PeaZip's"));
        QVERIFY(QCoreApplication::removeTranslator(&t));
    }
};

QTEST_GUILESS_MAIN(TestPeaZipTranslator)
#include "tst_peaziptranslator.moc"
