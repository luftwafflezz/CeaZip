// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/WebSearch
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/WebSearch.h"

#include <QTest>

using namespace ceazip::core;

class TestWebSearch : public QObject
{
    Q_OBJECT

private slots:
    // PeaZip's 18 engines, in its order, Google first chosen.
    void engines()
    {
        const QList<WebEngine> &all = webEngines();
        QCOMPARE(all.size(), 18);
        QCOMPARE(all.first().name, QStringLiteral("Amazon"));
        QCOMPARE(all.last().name, QStringLiteral("YouTube"));
        QCOMPARE(all.at(kDefaultWebEngine).name, QStringLiteral("Google"));
    }

    // Spaces become '+', as PeaZip's; other characters are encoded, so a
    // name with '&' or '#' stays one query.
    void queries()
    {
        const QList<WebEngine> &all = webEngines();
        QCOMPARE(webSearchUrl(all.at(kDefaultWebEngine), QStringLiteral("my file.zip")),
                 QUrl(QStringLiteral("https://www.google.com/search?q=my+file.zip")));
        QCOMPARE(webSearchUrl(all.at(4), QStringLiteral("a&b #1+2")).toString(QUrl::FullyEncoded),
                 QStringLiteral("https://duckduckgo.com/?q=a%26b+%231%2B2&ia=web"));
        // In the path, for Apple.
        QCOMPARE(webSearchUrl(all.at(1), QStringLiteral("x/y z")).toString(QUrl::FullyEncoded),
                 QStringLiteral("https://www.apple.com/search/x%2Fy+z?src=serp"));
        QCOMPARE(webSearchUrl(all.at(1), QStringLiteral("é")).toString(QUrl::FullyEncoded),
                 QStringLiteral("https://www.apple.com/search/%C3%A9?src=serp"));
    }

    // Nothing to look for: the engine's home page.
    void emptyQuery()
    {
        QCOMPARE(webSearchUrl(webEngines().at(2), QStringLiteral("  ")), QUrl(QStringLiteral("https://www.bing.com")));
    }

    void everyEngineGivesAValidHttpsUrl()
    {
        for (const WebEngine &engine : webEngines()) {
            const QUrl url = webSearchUrl(engine, QStringLiteral("test name"));
            QVERIFY2(url.isValid() && url.scheme() == QStringLiteral("https"), qPrintable(engine.name));
            QVERIFY2(url.toString().contains(QStringLiteral("test+name")), qPrintable(url.toString()));
        }
    }
};

QTEST_GUILESS_MAIN(TestWebSearch)
#include "tst_websearch.moc"
