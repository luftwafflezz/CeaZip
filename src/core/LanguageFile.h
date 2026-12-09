// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: reading PeaZip's language files
//
// Translated to C++/Qt 6 from PeaZip's peach.pas and unitgwrap.pas
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#pragma once

#include "core/DefaultTexts.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <optional>
#include <string_view>

namespace ceazip::core {

// A PeaZip language file (lang/*.txt): a header, text groups of
// "key: text" lines, and an about text.
struct LanguageFile
{
    // Header lines as written ("Italiano", "11.5", "Translated by: ...").
    QString languageName;
    QString version;
    QString translators;
    QString lastRevisedBy;
    QString lastRevision;

    // Texts by "group/key" ("PeaZip/txt_done"); see text().
    QHash<QString, QString> texts;

    // The about text group's text, lines joined with '\n'.
    QString aboutText;

    bool contains(QStringView key, std::string_view group = kMainGroup) const;
    // The text for key in group, or an empty string.
    QString text(QStringView key, std::string_view group = kMainGroup) const;
};

// Parses a language file. Returns nothing when it does not start with
// PeaZip's declaration and header followed by the main text group, as
// load_texts and valorize_headers check.
//
// PeaZip assigns each line to a fixed variable by its position. Here texts
// are read by key, so a file from another PeaZip version, with keys added,
// removed or reordered, still gives the right text for every key it has.
std::optional<LanguageFile> parseLanguageFile(QStringView text);

// Reads a language file (UTF-8, with or without a BOM).
std::optional<LanguageFile> readLanguageFile(const QString &path);

struct LanguageFileInfo
{
    QString fileName;     // "it.txt", as stored in the settings.
    QString path;
    QString languageName; // From the file's header.
};

// Folders that may hold language files, in order of preference: CeaZip's
// own (~/.local/share/CeaZip/lang, then <data dir>/ceazip/lang), then an
// installed PeaZip's (<data dir>/peazip/lang, /usr/lib/peazip/res/share/lang,
// /opt/peazip/res/share/lang).
QStringList languageFolders();

// The valid language files in folders, sorted by language name. When two
// folders have a file of the same name, the earlier folder's is used.
QList<LanguageFileInfo> findLanguageFiles(const QStringList &folders);

} // namespace ceazip::core
