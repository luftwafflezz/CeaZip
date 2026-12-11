// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: searching the web for a name
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (run_websearch) and unitweb.pas
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "core/WebSearch.h"

namespace ceazip::core {

const QList<WebEngine> &webEngines()
{
    // run_websearch(). SourceForge without PeaZip's "os:windows".
    static const QList<WebEngine> engines = {
        {QStringLiteral("Amazon"), QStringLiteral("https://www.amazon.com/s?k=%1"), QStringLiteral("https://www.amazon.com")},
        {QStringLiteral("Apple"), QStringLiteral("https://www.apple.com/search/%1?src=serp"), QStringLiteral("https://www.apple.com")},
        {QStringLiteral("Bing"), QStringLiteral("https://www.bing.com/search?q=%1"), QStringLiteral("https://www.bing.com")},
        {QStringLiteral("Britannica"), QStringLiteral("https://www.britannica.com/search?query=%1"),
         QStringLiteral("https://www.britannica.com")},
        {QStringLiteral("DuckDuckGo"), QStringLiteral("https://duckduckgo.com/?q=%1&ia=web"), QStringLiteral("https://duckduckgo.com")},
        {QStringLiteral("GitHub"), QStringLiteral("https://github.com/search?q=%1"), QStringLiteral("https://github.com")},
        {QStringLiteral("Google"), QStringLiteral("https://www.google.com/search?q=%1"), QStringLiteral("https://www.google.com")},
        {QStringLiteral("Google Translate"), QStringLiteral("https://translate.google.com/?sl=auto&tl=en&text=%1"),
         QStringLiteral("https://translate.google.com")},
        {QStringLiteral("IMDB"), QStringLiteral("https://www.imdb.com/find?s=all&q=%1"), QStringLiteral("https://www.imdb.com")},
        {QStringLiteral("LinkedIn"), QStringLiteral("https://www.linkedin.com/search/results/all/?keywords=%1"),
         QStringLiteral("https://www.linkedin.com")},
        {QStringLiteral("Reddit"), QStringLiteral("https://www.reddit.com/search?q=%1"), QStringLiteral("https://www.reddit.com")},
        {QStringLiteral("Repology"), QStringLiteral("https://repology.org/projects/?search=%1"), QStringLiteral("https://repology.org")},
        {QStringLiteral("SourceForge"), QStringLiteral("https://sourceforge.net/directory/?q=%1"), QStringLiteral("https://sourceforge.net")},
        {QStringLiteral("Stackoverflow"), QStringLiteral("https://stackoverflow.com/search?q=%1"),
         QStringLiteral("https://stackoverflow.com")},
        {QStringLiteral("Wikibooks"), QStringLiteral("https://wikibooks.org/w/index.php?go=Go&search=%1"),
         QStringLiteral("https://wikibooks.org")},
        {QStringLiteral("Wikipedia"), QStringLiteral("https://www.wikipedia.org/wiki/Special:Search?search=%1&fulltext=Search"),
         QStringLiteral("https://www.wikipedia.org")},
        {QStringLiteral("Wiktionary"), QStringLiteral("https://www.wiktionary.org/wiki/Special:Search?search=%1&fulltext=Search"),
         QStringLiteral("https://www.wiktionary.org")},
        {QStringLiteral("YouTube"), QStringLiteral("https://www.youtube.com/results?search_query=%1"),
         QStringLiteral("https://www.youtube.com")},
    };
    return engines;
}

QUrl webSearchUrl(const WebEngine &engine, const QString &query)
{
    const QString text = query.trimmed();
    if (text.isEmpty())
        return QUrl(engine.home);
    // Each word encoded on its own (UTF-8, '+' and '/' too), joined by '+'.
    QStringList words;
    const QStringList parts = text.split(QLatin1Char(' '));
    for (const QString &part : parts)
        words << QString::fromLatin1(QUrl::toPercentEncoding(part));
    return QUrl(engine.search.arg(words.join(QLatin1Char('+'))), QUrl::StrictMode);
}

} // namespace ceazip::core
