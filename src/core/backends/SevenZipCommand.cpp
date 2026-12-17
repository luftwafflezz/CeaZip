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
#include <QHash>
#include <QSet>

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

// How long the start of path with depth names is; -1 when it has fewer.
qsizetype startLength(const QString &path, qsizetype depth)
{
    qsizetype at = -1;
    for (qsizetype names = 1; names < depth; ++names) {
        at = path.indexOf(QLatin1Char('/'), at + 1);
        if (at < 0)
            return -1;
    }
    const qsizetype end = path.indexOf(QLatin1Char('/'), at + 1);
    return end < 0 ? path.size() : end;
}

// The last length characters of the first size of path and of value,
// compared from the end.
int backwards(const QString &path, const QString &value, qsizetype size, qsizetype length)
{
    for (qsizetype at = size - 1; at >= size - length; --at) {
        if (path.at(at) != value.at(at))
            return path.at(at) < value.at(at) ? -1 : 1;
    }
    return 0;
}

} // namespace

std::optional<QStringList> sevenZipLookAlikes(const QStringList &selected, const QList<ArchiveEntry> &entries,
                                              QString *unnamed)
{
    QStringList excluded;
    QSet<QString> excludedSet;
    // Each selected item, and with the folders above it: views into selected.
    QSet<QStringView> chosen;
    QSet<QStringView> chosenAndAbove;
    // Depth -> length -> the entries with a start that long, of so many names.
    QHash<qsizetype, QHash<qsizetype, QList<int>>> byDepth;
    // (Depth, length) -> offset -> those entries, sorted by their start
    // from that offset on.
    QHash<std::pair<qsizetype, qsizetype>, QHash<qsizetype, QList<int>>> sortedFrom;
    // (Depth, length) -> those entries, sorted by their start read from
    // its end.
    QHash<std::pair<qsizetype, qsizetype>, QList<int>> sortedBack;
    QList<QStringList> listed; // Each entry's names, for patterns with '*'.
    for (const QString &item : selected) {
        if (!item.contains(QChar::ReplacementCharacter))
            continue;
        if (chosen.isEmpty()) {
            for (const QString &each : selected) {
                const QStringView whole(each);
                chosen.insert(whole);
                chosenAndAbove.insert(whole);
                for (qsizetype at = each.indexOf(QLatin1Char('/')); at >= 0; at = each.indexOf(QLatin1Char('/'), at + 1))
                    chosenAndAbove.insert(whole.left(at));
            }
        }
        QString pattern = item;
        pattern.replace(QChar::ReplacementCharacter, QLatin1Char('?'));
        const qsizetype depth = pattern.count(QLatin1Char('/')) + 1;
        // As 7-Zip matches it: the start of the path, as many names.
        QList<int> matching;
        if (pattern.contains(QLatin1Char('*'))) {
            if (listed.isEmpty()) {
                listed.reserve(entries.size());
                for (const ArchiveEntry &entry : entries)
                    listed << entry.path.split(QLatin1Char('/'));
            }
            const QStringList parts = pattern.split(QLatin1Char('/'));
            for (int i = 0; i < listed.size(); ++i) {
                const QStringList &names = listed.at(i);
                bool matches = names.size() >= parts.size();
                for (qsizetype p = 0; matches && p < parts.size(); ++p)
                    matches = matchesWildcard(parts.at(p), names.at(p));
                if (matches)
                    matching << i;
            }
        } else {
            // '?' is one character: only starts as long, of as many names,
            // and alike where the pattern has its own characters. Those
            // found among the entries sharing a run of its own characters,
            // by a range in the entries sorted: first its start, before its
            // first '?', in them sorted from the front; then its end, after
            // its last '?', in them sorted from the back; then, while over
            // 16 share those, each run between, in them sorted from where
            // it starts. The narrowest range is checked one by one.
            if (!byDepth.contains(depth)) {
                QHash<qsizetype, QList<int>> &lengths = byDepth[depth];
                for (int i = 0; i < entries.size(); ++i) {
                    const qsizetype length = startLength(entries.at(i).path, depth);
                    if (length >= 0)
                        lengths[length].append(i);
                }
            }
            const qsizetype size = pattern.size();
            const QList<int> group = byDepth.value(depth).value(size);
            QHash<qsizetype, QList<int>> &sorted = sortedFrom[{depth, size}];
            // The narrowest range: of the entries sorted from bestFrom on,
            // from the back (-2), or of group itself (-1). Found again at
            // the end: sorting more moves those already sorted.
            qsizetype bestFrom = -1;
            qsizetype first = 0;
            qsizetype last = group.size();
            const qsizetype lastWild = pattern.lastIndexOf(QLatin1Char('?'));
            if (lastWild + 1 < size && last > 16) {
                auto found = sortedBack.find({depth, size});
                if (found == sortedBack.end()) {
                    QList<int> order = group;
                    std::sort(order.begin(), order.end(), [&entries, size](int l, int r) {
                        return backwards(entries.at(l).path, entries.at(r).path, size, size) < 0;
                    });
                    found = sortedBack.insert({depth, size}, order);
                }
                const QList<int> &order = *found;
                const qsizetype length = size - lastWild - 1;
                const auto lower = std::lower_bound(order.cbegin(), order.cend(), pattern,
                                                    [&entries, size, length](int i, const QString &value) {
                                                        return backwards(entries.at(i).path, value, size, length) < 0;
                                                    });
                const auto upper = std::upper_bound(lower, order.cend(), pattern,
                                                    [&entries, size, length](const QString &value, int i) {
                                                        return backwards(entries.at(i).path, value, size, length) > 0;
                                                    });
                bestFrom = -2;
                first = lower - order.cbegin();
                last = upper - order.cbegin();
            }
            // The runs from the front, but the one at the end: looked for
            // above.
            for (qsizetype from = 0; from < lastWild && last - first > 16;) {
                if (pattern.at(from) == QLatin1Char('?')) {
                    ++from;
                    continue;
                }
                qsizetype to = pattern.indexOf(QLatin1Char('?'), from);
                if (to < 0)
                    to = size;
                const QStringView run = QStringView(pattern).mid(from, to - from);
                auto tail = [&entries, from, size](int i) {
                    return QStringView(entries.at(i).path).mid(from, size - from);
                };
                auto found = sorted.find(from);
                if (found == sorted.end()) {
                    QList<int> order = group;
                    std::sort(order.begin(), order.end(),
                              [&tail](int l, int r) { return tail(l).compare(tail(r)) < 0; });
                    found = sorted.insert(from, order);
                }
                const QList<int> &order = *found;
                const auto lower = std::lower_bound(order.cbegin(), order.cend(), run, [&tail](int i, QStringView value) {
                    return tail(i).left(value.size()).compare(value) < 0;
                });
                const auto upper = std::upper_bound(lower, order.cend(), run, [&tail](QStringView value, int i) {
                    return value.compare(tail(i).left(value.size())) < 0;
                });
                if (upper - lower < last - first) {
                    bestFrom = from;
                    first = lower - order.cbegin();
                    last = upper - order.cbegin();
                }
                from = to;
            }
            const QList<int> &candidates = bestFrom == -1 ? group
                                         : bestFrom == -2 ? sortedBack[{depth, size}]
                                                          : sorted[bestFrom];
            for (qsizetype at = first; at < last; ++at) {
                const QString &path = entries.at(candidates.at(at)).path;
                bool alike = true;
                for (qsizetype c = 0; alike && c < size; ++c)
                    alike = pattern.at(c) == QLatin1Char('?') || pattern.at(c) == path.at(c);
                if (alike)
                    matching << candidates.at(at);
            }
            std::sort(matching.begin(), matching.end());
        }
        for (const int i : std::as_const(matching)) {
            const QString alike = entries.at(i).path.left(startLength(entries.at(i).path, depth));
            if (alike == item || excludedSet.contains(alike))
                continue;
            // Selected too: it, or a folder above it.
            bool selectedToo = chosen.contains(alike);
            for (qsizetype at = alike.indexOf(QLatin1Char('/')); !selectedToo && at >= 0;
                 at = alike.indexOf(QLatin1Char('/'), at + 1))
                selectedToo = chosen.contains(QStringView(alike).left(at));
            if (selectedToo)
                continue;
            if (hasWildcards(alike) || alike.contains(QChar::ReplacementCharacter) || chosenAndAbove.contains(alike)) {
                if (unnamed)
                    *unnamed = alike;
                return std::nullopt;
            }
            excluded << alike;
            excludedSet.insert(alike);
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
