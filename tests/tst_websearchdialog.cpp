// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/WebSearchDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/WebSearchDialog.h"
#include "core/WebSearch.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QTest>

using namespace ceazip;

class TestWebSearchDialog : public QObject
{
    Q_OBJECT

private slots:
    void searchesTheChosenEngine()
    {
        app::WebSearchDialog dialog(QStringLiteral("a b.zip"), {core::kDefaultWebEngine}, false);
        QCOMPARE(dialog.findChild<QLineEdit *>(QStringLiteral("query"))->text(), QStringLiteral("a b.zip"));
        QCOMPARE(dialog.urls(), QList<QUrl>{QUrl(QStringLiteral("https://www.google.com/search?q=a+b.zip"))});
        QCOMPARE(dialog.engines(), QList<int>{core::kDefaultWebEngine});
    }

    // One engine at a time unless "several" is on (unitweb's
    // CheckGroupWebItemClick and CheckBoxMultiWebClick).
    void oneEngineUnlessSeveral()
    {
        app::WebSearchDialog dialog(QStringLiteral("x"), {core::kDefaultWebEngine}, false);
        const auto engine = [&dialog](int index) {
            return dialog.findChild<QCheckBox *>(QStringLiteral("engine%1").arg(index));
        };
        engine(2)->click();
        QCOMPARE(dialog.engines(), QList<int>{2});
        dialog.findChild<QCheckBox *>(QStringLiteral("several"))->click();
        engine(4)->click();
        QCOMPARE(dialog.engines(), (QList<int>{2, 4}));
        QCOMPARE(dialog.urls().size(), 2);
        // Unchecking the last one with "several" on: it stays.
        engine(4)->click();
        QCOMPARE(dialog.engines(), QList<int>{2});
        engine(2)->click();
        QCOMPARE(dialog.engines(), QList<int>{2});
        engine(4)->click();
        // Back to one: the first checked stays.
        dialog.findChild<QCheckBox *>(QStringLiteral("several"))->click();
        QCOMPARE(dialog.engines(), QList<int>{2});
        // Clicking the checked one leaves it checked: always one.
        engine(2)->click();
        QCOMPARE(dialog.engines(), QList<int>{2});
    }

    void noEngineGivesDefault()
    {
        app::WebSearchDialog dialog(QString(), {}, false);
        QCOMPARE(dialog.engines(), QList<int>{core::kDefaultWebEngine});
        QCOMPARE(dialog.urls(), QList<QUrl>{QUrl(QStringLiteral("https://www.google.com"))});
    }
};

QTEST_MAIN(TestWebSearchDialog)
#include "tst_websearchdialog.moc"
