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
#include <bit>
#include <cstring>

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

// Whether to stop: cancel, looked at again once some units of work were
// spent since it last was (one a cheap step: a character or two compared,
// an entry gone through), and for good once set.
class Stop
{
public:
    explicit Stop(const std::atomic<bool> *cancel)
        : m_cancel(cancel)
    {
    }

    // units more spent; true once cancel was seen set.
    bool spend(qint64 units)
    {
        if (!m_cancel || m_stopped)
            return m_stopped;
        m_left -= units;
        if (m_left > 0)
            return false;
        m_left = kEvery;
        m_stopped = m_cancel->load(std::memory_order_relaxed);
        return m_stopped;
    }

    bool stopped() const { return m_stopped; }

private:
    // Some microseconds here.
    static constexpr qint64 kEvery = 4096;
    const std::atomic<bool> *m_cancel;
    qint64 m_left = 0;
    bool m_stopped = false;
};

// One name against a 7-Zip wildcard: '?' is any one character, '*' any
// run of them. Each step spent in stop: false once it is set.
bool matchesWildcard(QStringView pattern, QStringView name, Stop &stop)
{
    qsizetype p = 0;
    qsizetype n = 0;
    qsizetype star = -1;
    qsizetype resume = 0;
    while (n < name.size()) {
        if (stop.spend(1))
            return false;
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

// How many of the size characters from a and b on are alike: the first
// few one by one (most differ soon), then some at once.
qsizetype alikeAfter(const QChar *a, const QChar *b, qsizetype size)
{
    constexpr qsizetype kFirst = 8;
    constexpr qsizetype kAtOnce = 16;
    const qsizetype first = std::min(size, kFirst);
    qsizetype alike = std::mismatch(a, a + first, b).first - a;
    if (alike < first)
        return alike;
    while (alike + kAtOnce <= size && std::memcmp(a + alike, b + alike, kAtOnce * sizeof(QChar)) == 0)
        alike += kAtOnce;
    return alike + (std::mismatch(a + alike, a + size, b + alike).first - (a + alike));
}

// The same backwards: how many of the size characters before a and b are
// alike, from there back.
qsizetype alikeBefore(const QChar *a, const QChar *b, qsizetype size)
{
    constexpr qsizetype kFirst = 8;
    constexpr qsizetype kAtOnce = 16;
    using Back = std::reverse_iterator<const QChar *>;
    const qsizetype first = std::min(size, kFirst);
    qsizetype alike = std::mismatch(Back(a), Back(a - first), Back(b)).first - Back(a);
    if (alike < first)
        return alike;
    while (alike + kAtOnce <= size
           && std::memcmp(a - alike - kAtOnce, b - alike - kAtOnce, kAtOnce * sizeof(QChar)) == 0)
        alike += kAtOnce;
    return alike + (std::mismatch(Back(a - alike), Back(a - size), Back(b - alike)).first - Back(a - alike));
}

// The length characters from a and b on, compared as
// QStringView::compare() does; spent in stop.
int forwards(const QChar *a, const QChar *b, qsizetype length, Stop &stop)
{
    const qsizetype alike = alikeAfter(a, b, length);
    stop.spend(1 + alike / 16);
    if (alike < length)
        return a[alike] < b[alike] ? -1 : 1;
    return 0;
}

// The length characters before a and b, compared from there backwards;
// spent in stop.
int backwards(const QChar *a, const QChar *b, qsizetype length, Stop &stop)
{
    const qsizetype alike = alikeBefore(a, b, length);
    stop.spend(1 + alike / 16);
    if (alike < length)
        return a[-alike - 1] < b[-alike - 1] ? -1 : 1;
    return 0;
}

// order sorted by less, which spends in stop; false, half done, once that
// is set. In blocks, then merged a step at a time: each short enough to
// stop after.
template<typename Less>
bool sortStoppable(QList<int> &order, Less less, const Stop &stop)
{
    constexpr qsizetype kBlock = 32;
    const qsizetype size = order.size();
    for (qsizetype at = 0; at < size; at += kBlock) {
        std::sort(order.begin() + at, order.begin() + std::min(at + kBlock, size), less);
        if (stop.stopped())
            return false;
    }
    QList<int> merged(size);
    for (qsizetype width = kBlock; width < size; width *= 2) {
        const int *from = order.constData();
        int *into = merged.data();
        for (qsizetype at = 0; at < size; at += 2 * width) {
            const qsizetype middle = std::min(at + width, size);
            const qsizetype end = std::min(at + 2 * width, size);
            // As std::merge: the left one first of two alike.
            qsizetype l = at;
            qsizetype r = middle;
            qsizetype out = at;
            while (l < middle && r < end) {
                into[out++] = less(from[r], from[l]) ? from[r++] : from[l++];
                if (stop.stopped())
                    return false;
            }
            std::copy(from + l, from + middle, into + out);
            std::copy(from + r, from + end, into + out + (middle - l));
        }
        order.swap(merged);
    }
    return true;
}

// Room in set for one more without it growing: grown itself, it is one
// long step (millions moved at once). Copied instead into one twice as
// large, spending in stop: false, the set as it was, once that is set.
bool roomForOne(QSet<QStringView> &set, Stop &stop)
{
    if (set.size() < set.capacity())
        return true;
    QSet<QStringView> larger;
    larger.reserve(std::max<qsizetype>(2 * set.capacity(), 64));
    for (const QStringView each : std::as_const(set)) {
        larger.insert(each);
        if (stop.spend(1 + each.size() / 16))
            return false;
    }
    set.swap(larger);
    return true;
}

} // namespace

std::optional<QStringList> sevenZipLookAlikes(const QStringList &selected, const QList<ArchiveEntry> &entries,
                                              QString *unnamed, const std::atomic<bool> *cancel, bool *cancelled)
{
    if (cancelled)
        *cancelled = false;
    // Spent in all that grows with the entries and the items selected.
    Stop stop(cancel);
    auto stopped = [cancelled]() -> std::optional<QStringList> {
        if (cancelled)
            *cancelled = true;
        return std::nullopt;
    };
    // About a step for each of these characters.
    auto units = [](const QString &text) { return 1 + text.size() / 16; };
    QStringList excluded;
    // Those excluded: views into the entries' paths.
    QSet<QStringView> excludedSet;
    // Each selected item, and the folders above them: views into selected.
    // These sets, and lookedFor below, grow by roomForOne(): nothing long
    // done at once, nothing heavy to free when stopped.
    QSet<QStringView> chosen;
    QSet<QStringView> above;
    // Depth -> length -> the entries with a start that long, of so many names.
    QHash<qsizetype, QHash<qsizetype, QList<int>>> byDepth;
    // Each entry's path, found once (the entries are large).
    QList<const QChar *> text;
    // (Depth, length) -> offset -> those entries, sorted by their start
    // from that offset on.
    QHash<std::pair<qsizetype, qsizetype>, QHash<qsizetype, QList<int>>> sortedFrom;
    // (Depth, length) -> offset -> those entries, sorted by their start
    // before that offset, read from there backwards.
    QHash<std::pair<qsizetype, qsizetype>, QHash<qsizetype, QList<int>>> sortedBefore;
    // (Depth, length) -> how many patterns without '*' are yet to be looked
    // for among those entries.
    QHash<std::pair<qsizetype, qsizetype>, int> waiting;
    // The patterns looked for: the same twice matches nothing new.
    QSet<QStringView> lookedFor;
    for (const QString &item : selected) {
        if (stop.spend(units(item)))
            return stopped();
        if (item.contains(QChar::ReplacementCharacter) && !item.contains(QLatin1Char('*'))
            && !lookedFor.contains(item)) {
            if (!roomForOne(lookedFor, stop))
                return stopped();
            lookedFor.insert(item);
            ++waiting[{item.count(QLatin1Char('/')) + 1, item.size()}];
        }
    }
    lookedFor.clear();
    for (const QString &item : selected) {
        if (stop.spend(units(item)))
            return stopped();
        if (!item.contains(QChar::ReplacementCharacter) || lookedFor.contains(item))
            continue;
        if (!roomForOne(lookedFor, stop))
            return stopped();
        lookedFor.insert(item);
        if (chosen.isEmpty()) {
            for (const QString &each : selected) {
                const QStringView whole(each);
                if (!roomForOne(chosen, stop))
                    return stopped();
                chosen.insert(whole);
                // From the nearest up, to one there already (and so those
                // above it).
                for (qsizetype at = each.lastIndexOf(QLatin1Char('/')); at >= 0;
                     at = at > 0 ? each.lastIndexOf(QLatin1Char('/'), at - 1) : -1) {
                    if (above.contains(whole.left(at)))
                        break;
                    if (!roomForOne(above, stop))
                        return stopped();
                    above.insert(whole.left(at));
                }
                if (stop.spend(units(each)))
                    return stopped();
            }
        }
        QString pattern = item;
        pattern.replace(QChar::ReplacementCharacter, QLatin1Char('?'));
        const qsizetype depth = pattern.count(QLatin1Char('/')) + 1;
        // As 7-Zip matches it: the start of the path, as many names.
        QList<int> matching;
        if (pattern.contains(QLatin1Char('*'))) {
            // Each entry's names found in its path as they are matched:
            // nothing made for them (millions of names), nothing to free.
            const QStringList parts = pattern.split(QLatin1Char('/'));
            for (int i = 0; i < entries.size(); ++i) {
                const QString &path = entries.at(i).path;
                bool matches = true;
                qsizetype from = 0;
                for (qsizetype p = 0; matches && p < parts.size(); ++p) {
                    // Fewer names than the pattern has.
                    if (from > path.size()) {
                        matches = false;
                        break;
                    }
                    qsizetype to = path.indexOf(QLatin1Char('/'), from);
                    if (to < 0)
                        to = path.size();
                    matches = !stop.spend(1 + (to - from) / 16)
                              && matchesWildcard(parts.at(p), QStringView(path).sliced(from, to - from), stop);
                    from = to + 1;
                }
                if (stop.spend(1))
                    return stopped();
                if (matches)
                    matching << i;
            }
        } else {
            // '?' is one character: only starts as long, of as many names,
            // and alike where the pattern has its own characters. Those
            // found among the entries sharing a run of its own characters,
            // by a range in the entries sorted: its last run, in them
            // sorted backwards from where it ends; its first, in them
            // sorted from where it starts; then, while over 16 share
            // those, each run between, in them sorted from where it
            // starts. The narrowest range is checked one by one. Not
            // sorted for fewer patterns than a sort takes passes: each
            // checks them all then.
            if (!byDepth.contains(depth)) {
                QHash<qsizetype, QList<int>> &lengths = byDepth[depth];
                if (text.isEmpty()) {
                    text.reserve(entries.size());
                    for (const ArchiveEntry &entry : entries) {
                        text << entry.path.constData();
                        if (stop.spend(1))
                            return stopped();
                    }
                }
                for (int i = 0; i < entries.size(); ++i) {
                    const qsizetype length = startLength(entries.at(i).path, depth);
                    if (length >= 0)
                        lengths[length].append(i);
                    if (stop.spend(1 + (length < 0 ? entries.at(i).path.size() : length) / 16))
                        return stopped();
                }
            }
            const qsizetype size = pattern.size();
            const QList<int> group = byDepth.value(depth).value(size);
            // This one too.
            const int left = waiting[{depth, size}]--;
            QHash<qsizetype, QList<int>> &sortedAfter = sortedFrom[{depth, size}];
            QHash<qsizetype, QList<int>> &sortedBack = sortedBefore[{depth, size}];
            // The runs of the pattern's own characters, [from, to).
            QList<std::pair<qsizetype, qsizetype>> runs;
            for (qsizetype from = 0; from < size;) {
                if (pattern.at(from) == QLatin1Char('?')) {
                    ++from;
                    continue;
                }
                qsizetype to = pattern.indexOf(QLatin1Char('?'), from);
                if (to < 0)
                    to = size;
                runs.append({from, to});
                from = to;
            }
            // The narrowest range: of the entries sorted from bestAt on
            // (backwards when back), or of group itself (bestAt -1). Found
            // again at the end: sorting more moves those already sorted.
            qsizetype bestAt = -1;
            bool back = false;
            qsizetype first = 0;
            qsizetype last = group.size();
            // Narrowed by the run [from, to), forwards or backwards; false
            // when stopped.
            auto narrow = [&](qsizetype from, qsizetype to, bool fromEnd) {
                const qsizetype at = fromEnd ? to : from;
                QHash<qsizetype, QList<int>> &sorted = fromEnd ? sortedBack : sortedAfter;
                auto found = sorted.find(at);
                if (found == sorted.end()) {
                    if (left <= std::bit_width(quint64(group.size())))
                        return true;
                    QList<int> order = group;
                    const bool done =
                        fromEnd ? sortStoppable(
                                         order,
                                         [&text, at, &stop](int l, int r) {
                                             return backwards(text.at(l) + at, text.at(r) + at, at, stop) < 0;
                                         },
                                         stop)
                                   : sortStoppable(
                                         order,
                                         [&text, at, size, &stop](int l, int r) {
                                             return forwards(text.at(l) + at, text.at(r) + at, size - at, stop) < 0;
                                         },
                                         stop);
                    if (!done)
                        return false;
                    found = sorted.insert(at, order);
                }
                const QList<int> &order = *found;
                const QChar *run = pattern.constData() + (fromEnd ? to : from);
                const qsizetype length = to - from;
                qsizetype lower = 0;
                qsizetype upper = 0;
                if (fromEnd) {
                    lower = std::lower_bound(order.cbegin(), order.cend(), run,
                                             [&text, at, length, &stop](int i, const QChar *value) {
                                                 return backwards(text.at(i) + at, value, length, stop) < 0;
                                             })
                            - order.cbegin();
                    upper = std::upper_bound(order.cbegin() + lower, order.cend(), run,
                                             [&text, at, length, &stop](const QChar *value, int i) {
                                                 return backwards(text.at(i) + at, value, length, stop) > 0;
                                             })
                            - order.cbegin();
                } else {
                    lower = std::lower_bound(order.cbegin(), order.cend(), run,
                                             [&text, at, length, &stop](int i, const QChar *value) {
                                                 return forwards(text.at(i) + at, value, length, stop) < 0;
                                             })
                            - order.cbegin();
                    upper = std::upper_bound(order.cbegin() + lower, order.cend(), run,
                                             [&text, at, length, &stop](const QChar *value, int i) {
                                                 return forwards(text.at(i) + at, value, length, stop) > 0;
                                             })
                            - order.cbegin();
                }
                if (upper - lower < last - first) {
                    bestAt = at;
                    back = fromEnd;
                    first = lower;
                    last = upper;
                }
                return !stop.stopped();
            };
            if (!runs.isEmpty() && last - first > 16 && !narrow(runs.last().first, runs.last().second, true))
                return stopped();
            if (runs.size() > 1 && last - first > 16 && !narrow(runs.first().first, runs.first().second, false))
                return stopped();
            for (qsizetype r = 1; r + 1 < runs.size() && last - first > 16; ++r) {
                if (!narrow(runs.at(r).first, runs.at(r).second, false))
                    return stopped();
            }
            const QList<int> &candidates = bestAt == -1 ? group
                                         : back       ? sortedBack[bestAt]
                                                      : sortedAfter[bestAt];
            for (qsizetype at = first; at < last; ++at) {
                const QChar *path = text.at(candidates.at(at));
                bool alike = true;
                qsizetype compared = 0;
                for (qsizetype r = 0; alike && r < runs.size(); ++r) {
                    const auto [from, to] = runs.at(r);
                    const qsizetype same = alikeAfter(path + from, pattern.constData() + from, to - from);
                    compared += same;
                    alike = same == to - from;
                }
                if (alike)
                    matching << candidates.at(at);
                if (stop.spend(1 + compared / 16))
                    return stopped();
            }
            if (!sortStoppable(
                    matching,
                    [&stop](int l, int r) {
                        stop.spend(1);
                        return l < r;
                    },
                    stop))
                return stopped();
        }
        for (const int i : std::as_const(matching)) {
            const QString &path = entries.at(i).path;
            const QStringView alike = QStringView(path).left(startLength(path, depth));
            if (stop.spend(1 + alike.size() / 16))
                return stopped();
            if (alike == item || excludedSet.contains(alike))
                continue;
            // Selected too: it, or a folder above it.
            bool selectedToo = chosen.contains(alike);
            for (qsizetype at = alike.indexOf(QLatin1Char('/')); !selectedToo && at >= 0;
                 at = alike.indexOf(QLatin1Char('/'), at + 1))
                selectedToo = chosen.contains(alike.left(at));
            if (selectedToo)
                continue;
            if (alike.contains(QLatin1Char('*')) || alike.contains(QLatin1Char('?'))
                || alike.contains(QChar::ReplacementCharacter) || above.contains(alike)) {
                if (unnamed)
                    *unnamed = alike.toString();
                return std::nullopt;
            }
            if (!roomForOne(excludedSet, stop))
                return stopped();
            excluded << path.left(alike.size());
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
