// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for listing, testing and extracting with 7-Zip
//
// Translated to C++/Qt 6 from PeaZip's peach.pas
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

#include "core/backends/SevenZipCommand.h"

#include <QDir>

#include <algorithm>

namespace ceazip::core {

namespace {

QString overwriteSwitch(OverwritePolicy policy)
{
    switch (policy) {
    case OverwritePolicy::Skip:
        return QStringLiteral("-aos");
    case OverwritePolicy::RenameExtracted:
        return QStringLiteral("-aou");
    case OverwritePolicy::RenameExisting:
        return QStringLiteral("-aot");
    case OverwritePolicy::Overwrite:
        return QStringLiteral("-aoa");
    }
    return QStringLiteral("-aos");
}

} // namespace

QStringList sevenZipListArguments(const QString &archive)
{
    // listun7z_do(): "7z l -slt -bb0 -bse0 -bsp0 <archive>" (the -scc
    // charset switch it adds is for Windows consoles). CeaZip keeps error
    // messages (no -bse0) on stderr so it can show them.
    QStringList args{QStringLiteral("l")};
    // Not in PeaZip: -spd, so that the archive's name is a name ("q*.7z"
    // would also be qZ.7z).
    args << QStringLiteral("-slt") << QStringLiteral("-bb0") << QStringLiteral("-bsp0") << QStringLiteral("-spd")
         << QStringLiteral("--") << archive;
    return args;
}

QStringList sevenZipTestArguments(const QString &archive)
{
    // compose_un7z_cl(), mode 'test': verbose log, errors in the log,
    // progress on stderr.
    QStringList args{QStringLiteral("t"), QStringLiteral("-bb1"), QStringLiteral("-bse1"),
                     QStringLiteral("-bsp2"), QStringLiteral("-spd")};
    args << QStringLiteral("--") << archive;
    return args;
}

bool Filters::active() const
{
    const auto any = [](const QStringList &patterns) {
        return std::any_of(patterns.cbegin(), patterns.cend(), [](const QString &p) { return !p.trimmed().isEmpty(); });
    };
    return enabled && (any(includeOnly) || any(exclude));
}

QStringList sevenZipFilterSwitches(const Filters &filters, bool includes)
{
    QStringList switches;
    if (!filters.active())
        return switches;
    if (includes) {
        for (const QString &pattern : filters.includeOnly) {
            if (!pattern.trimmed().isEmpty())
                switches << (filters.includeRecursive ? QStringLiteral("-ir!") : QStringLiteral("-i!")) + pattern;
        }
    }
    for (const QString &pattern : filters.exclude) {
        if (!pattern.trimmed().isEmpty())
            switches << (filters.excludeRecursive ? QStringLiteral("-xr!") : QStringLiteral("-x!")) + pattern;
    }
    return switches;
}

bool hasWildcards(const QString &name)
{
    return name.contains(QLatin1Char('*')) || name.contains(QLatin1Char('?'));
}

bool sevenZipReadsPatterns(const QStringList &args)
{
    const qsizetype end = args.indexOf(QStringLiteral("--"));
    return !args.mid(0, end).contains(QStringLiteral("-spd"));
}

QStringList sevenZipExtractArguments(const QString &archive, const SevenZipExtractOptions &options)
{
    // compose_un7z_cl(), modes 'ext' and 'neutral': function, overwrite
    // policy, output folder, log switches, an -i! filter for each selected
    // item, then the archive.
    QStringList args{options.keepPaths ? QStringLiteral("x") : QStringLiteral("e"),
                     overwriteSwitch(options.overwrite)};
    if (!options.outputDirectory.isEmpty()) {
        QString out = QDir::cleanPath(options.outputDirectory);
        // notrailingsep(): drop a trailing separator, but keep "/" whole.
        while (out.size() > 1 && out.endsWith(QLatin1Char('/')))
            out.chop(1);
        args << QStringLiteral("-o") + out;
    }
    args << QStringLiteral("-bb1") << QStringLiteral("-bse1") << QStringLiteral("-bsp2");
    // Not in PeaZip: the archive's name and the names chosen from the
    // list are names, so '*' and '?' in them must not match others; not
    // with filters, whose wildcards -spd would turn off (see
    // sevenZipReadsPatterns()).
    const QStringList filters = sevenZipFilterSwitches(options.filters, options.items.isEmpty());
    if (filters.isEmpty())
        args << QStringLiteral("-spd");
    for (const QString &item : options.items)
        args << QStringLiteral("-i!") + item;
    args << filters;
    args << QStringLiteral("--") << archive;
    return args;
}

QByteArray sevenZipPasswordInput(const QString &password)
{
    const QString pw = password.isEmpty() ? QStringLiteral("default") : password;
    return pw.toUtf8() + '\n';
}

bool sevenZipOutputReportsWrongPassword(const QString &output)
{
    return output.contains(QLatin1StringView("Wrong password"), Qt::CaseInsensitive)
        || output.contains(QLatin1StringView("Cannot open encrypted archive"), Qt::CaseInsensitive);
}

QStringList sevenZipMatchingUndecodable(const QStringList &arguments)
{
    const qsizetype end = arguments.indexOf(QStringLiteral("--"));
    QStringList matching = arguments;
    bool any = false;
    for (qsizetype i = 0; i < (end < 0 ? matching.size() : end); ++i) {
        QString &argument = matching[i];
        if (argument.startsWith(QStringLiteral("-i!")) && argument.contains(QChar::ReplacementCharacter)) {
            argument.replace(QChar::ReplacementCharacter, QLatin1Char('?'));
            any = true;
        }
    }
    if (any) {
        const qsizetype spd = matching.indexOf(QStringLiteral("-spd"));
        if (spd >= 0 && (end < 0 || spd < end))
            matching.removeAt(spd);
    }
    return matching;
}

namespace {

// One name against a 7-Zip wildcard: '?' is any one character, '*' any
// run of them.
bool matchesWildcard(QStringView pattern, QStringView name)
{
    qsizetype p = 0;
    qsizetype n = 0;
    qsizetype star = -1;
    qsizetype resume = 0;
    while (n < name.size()) {
        if (p < pattern.size() && pattern[p] == QLatin1Char('*')) {
            star = p++;
            resume = n;
        } else if (p < pattern.size() && (pattern[p] == QLatin1Char('?') || pattern[p] == name[n])) {
            ++p;
            ++n;
        } else if (star >= 0) {
            p = star + 1;
            n = ++resume;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == QLatin1Char('*'))
        ++p;
    return p == pattern.size();
}

// path is folder or inside it.
bool isIn(const QString &path, const QString &folder)
{
    return path == folder || (path.startsWith(folder) && path.at(folder.size()) == QLatin1Char('/'));
}

} // namespace

std::optional<QStringList> sevenZipLookAlikes(const QStringList &selected, const QList<ArchiveEntry> &entries,
                                              QString *unnamed)
{
    QStringList excluded;
    QList<QStringList> listed; // Each entry's names, once needed.
    for (const QString &item : selected) {
        if (!item.contains(QChar::ReplacementCharacter))
            continue;
        if (listed.isEmpty()) {
            listed.reserve(entries.size());
            for (const ArchiveEntry &entry : entries)
                listed << entry.path.split(QLatin1Char('/'));
        }
        QStringList pattern = item.split(QLatin1Char('/'));
        for (QString &part : pattern)
            part.replace(QChar::ReplacementCharacter, QLatin1Char('?'));
        for (const QStringList &names : std::as_const(listed)) {
            if (names.size() < pattern.size())
                continue;
            bool matches = true;
            for (qsizetype i = 0; matches && i < pattern.size(); ++i)
                matches = matchesWildcard(pattern.at(i), names.at(i));
            if (!matches)
                continue;
            // As 7-Zip matches it: the start of the path, as many names.
            const QString alike = names.mid(0, pattern.size()).join(QLatin1Char('/'));
            if (alike == item || excluded.contains(alike))
                continue;
            if (std::any_of(selected.cbegin(), selected.cend(),
                            [&alike](const QString &chosen) { return isIn(alike, chosen); }))
                continue; // Selected too.
            if (hasWildcards(alike) || alike.contains(QChar::ReplacementCharacter)
                || std::any_of(selected.cbegin(), selected.cend(),
                               [&alike](const QString &chosen) { return isIn(chosen, alike); })) {
                if (unnamed)
                    *unnamed = alike;
                return std::nullopt;
            }
            excluded << alike;
        }
    }
    return excluded;
}

QStringList sevenZipWithListFile(const QStringList &arguments, const QString &listFile)
{
    const qsizetype end = arguments.indexOf(QStringLiteral("--"));
    if (end < 0 || end + 1 >= arguments.size())
        return arguments;
    QString archive = arguments.at(end + 1);
    // Without "--" a name starting so would be a switch or a list.
    if (archive.startsWith(QLatin1Char('-')) || archive.startsWith(QLatin1Char('@')))
        archive.prepend(QStringLiteral("./"));
    return arguments.mid(0, end) + QStringList{QStringLiteral("-scsUTF-8"), archive, QLatin1Char('@') + listFile};
}

bool sevenZipListKeeps(const QString &path)
{
    auto trimmed = [](QChar c) {
        return c == QLatin1Char(' ') || c == QLatin1Char('\t') || c == QLatin1Char('\n') || c == QLatin1Char('\r');
    };
    if (path.isEmpty())
        return true;
    if (trimmed(path.front()) || trimmed(path.back()))
        return false;
    return !(path.size() >= 2 && path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"')));
}

} // namespace ceazip::core
