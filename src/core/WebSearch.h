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

#pragma once

#include <QList>
#include <QString>
#include <QUrl>

namespace ceazip::core {

// A search engine: its name, its search address with %1 where the query
// goes, and its home page (for an empty query).
struct WebEngine
{
    QString name;
    QString search;
    QString home;
};

// PeaZip's engines, in its order.
const QList<WebEngine> &webEngines();

// Google, as PeaZip chooses first.
inline constexpr int kDefaultWebEngine = 6;

// The address searching engine for query: spaces as '+' (as PeaZip),
// everything else encoded; the home page when query is blank.
QUrl webSearchUrl(const WebEngine &engine, const QString &query);

} // namespace ceazip::core
