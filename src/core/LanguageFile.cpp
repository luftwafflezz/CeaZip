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

#include "core/LanguageFile.h"

#include "core/TextLines.h"

#include <QDir>
#include <QHash>
#include <QFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace ceazip::core {

namespace {

constexpr QLatin1StringView kDeclaration("=== PeaZip language file ===");
// load_texts accepts this misspelling as well.
constexpr QLatin1StringView kDeclarationAlt("== PeaZip language file ===");
constexpr QLatin1StringView kMainGroupStart("=== PeaZip text group ===");
constexpr QLatin1StringView kAboutGroup("about");

QString groupKey(std::string_view group, QStringView key)
{
    return QString::fromLatin1(group.data(), qsizetype(group.size())) + QLatin1Char('/')
        + key.toString();
}

// "=== PeaZip text group ===" -> "PeaZip"; anything else (including the
// "=== end ... ===" lines) -> empty.
QStringView groupStart(QStringView line)
{
    constexpr QLatin1StringView prefix("=== ");
    constexpr QLatin1StringView suffix(" text group ===");
    if (!line.startsWith(prefix) || !line.endsWith(suffix)
        || line.startsWith(QLatin1StringView("=== end ")))
        return {};
    return line.sliced(prefix.size(), line.size() - prefix.size() - suffix.size());
}

bool isGroupEnd(QStringView line)
{
    return line.startsWith(QLatin1StringView("=== end ")) && line.endsWith(QLatin1StringView(" ==="));
}

bool isKey(QStringView key)
{
    return !key.isEmpty() && std::all_of(key.begin(), key.end(), [](QChar c) {
        return c.isLetterOrNumber() || c == QLatin1Char('_');
    });
}

} // namespace

bool LanguageFile::contains(QStringView key, std::string_view group) const
{
    return texts.contains(groupKey(group, key));
}

QString LanguageFile::text(QStringView key, std::string_view group) const
{
    return texts.value(groupKey(group, key));
}

std::optional<LanguageFile> parseLanguageFile(QStringView text)
{
    const QList<QStringView> lines = splitTextLines(text);
    // load_texts: the declaration, language and version; valorize_headers:
    // translators, last reviser, revision date, a blank line, then the
    // main text group.
    constexpr qsizetype kHeaderLines = 8;
    if (lines.size() < kHeaderLines)
        return std::nullopt;
    if (lines[0] != kDeclaration && lines[0] != kDeclarationAlt)
        return std::nullopt;
    if (lines[7] != kMainGroupStart)
        return std::nullopt;

    LanguageFile file;
    file.languageName = lines[1].toString();
    file.version = lines[2].toString();
    file.translators = lines[3].toString();
    file.lastRevisedBy = lines[4].toString();
    file.lastRevision = lines[5].toString();

    QString group;
    for (qsizetype i = 7; i < lines.size(); ++i) {
        const QStringView line = lines[i];
        if (const QStringView start = groupStart(line); !start.isEmpty()) {
            group = start.toString();
            if (group == kAboutGroup) {
                // load_texts skips the line after the about group's start and
                // keeps every line after it, to the end of the file.
                QStringList about;
                for (qsizetype j = i + 2; j < lines.size(); ++j)
                    about << lines[j].toString();
                file.aboutText = about.join(QLatin1Char('\n'));
                break;
            }
            continue;
        }
        if (isGroupEnd(line)) {
            group.clear();
            continue;
        }
        if (group.isEmpty())
            continue;
        // valorize_text: the text starts two characters after the first
        // ':' (the colon and the space after it).
        const qsizetype colon = line.indexOf(QLatin1Char(':'));
        if (colon < 0 || !isKey(line.left(colon)))
            continue;
        file.texts.insert(group + QLatin1Char('/') + line.left(colon).toString(),
                          line.mid(colon + 2).toString());
    }
    return file;
}

std::optional<LanguageFile> readLanguageFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    return parseLanguageFile(QString::fromUtf8(file.readAll()));
}

QStringList languageFolders()
{
    const QStringList dataDirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    QStringList folders;
    folders << QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + QStringLiteral("/CeaZip/lang");
    for (const QString &dir : dataDirs)
        folders << dir + QStringLiteral("/ceazip/lang");
    folders << QStringLiteral("/usr/share/ceazip/lang");
    for (const QString &dir : dataDirs)
        folders << dir + QStringLiteral("/peazip/lang");
    folders << QStringLiteral("/usr/share/peazip/lang")
            << QStringLiteral("/usr/lib/peazip/res/share/lang")
            << QStringLiteral("/opt/peazip/res/share/lang");
    folders.removeDuplicates();
    return folders;
}

QList<LanguageFileInfo> findLanguageFiles(const QStringList &folders)
{
    QList<LanguageFileInfo> found;
    QSet<QString> seen;
    for (const QString &folder : folders) {
        const QDir dir(folder);
        const QStringList names =
            dir.entryList({QStringLiteral("*.txt")}, QDir::Files | QDir::Readable, QDir::Name);
        for (const QString &name : names) {
            if (seen.contains(name))
                continue;
            const QString path = dir.filePath(name);
            const std::optional<LanguageFile> file = readLanguageFile(path);
            if (!file)
                continue;
            seen.insert(name);
            found.append({name, path, file->languageName});
        }
    }
    // Names shown twice (fr.txt and fr_alt.txt are both "Français") show
    // their files too. default.txt is not shown: CeaZip has its English
    // built in.
    const QString builtIn = QStringLiteral("default.txt");
    QHash<QString, int> uses;
    for (const LanguageFileInfo &info : std::as_const(found)) {
        if (info.fileName != builtIn)
            ++uses[info.languageName];
    }
    for (LanguageFileInfo &info : found) {
        if (info.fileName != builtIn && uses.value(info.languageName) > 1)
            info.languageName += QStringLiteral(" (%1)").arg(info.fileName);
    }
    std::sort(found.begin(), found.end(), [](const LanguageFileInfo &a, const LanguageFileInfo &b) {
        return QString::localeAwareCompare(a.languageName, b.languageName) < 0;
    });
    return found;
}

} // namespace ceazip::core
