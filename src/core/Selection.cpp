// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: selecting items like the current one
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (select_by, apply_select)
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

#include "core/Selection.h"

namespace ceazip::core {

namespace {

// "yyyy" and ISO week number of a "YYYY-MM-DD..." date; empty if none.
QString isoWeek(const QDate &date)
{
    if (!date.isValid())
        return QString();
    int year = 0;
    const int week = date.weekNumber(&year);
    return QStringLiteral("%1-%2").arg(year).arg(week);
}

QString isoWeek(const QString &modified)
{
    return isoWeek(QDate::fromString(modified.left(10), QStringLiteral("yyyy-MM-dd")));
}

std::optional<quint64> sizeOf(const SelectItem &item, SizeOf which)
{
    if (item.folder)
        return std::nullopt;
    return which == SizeOf::Packed ? item.packed : item.size;
}

bool matches(const SelectItem &item, const SelectItem &current, SelectBy by, const QDateTime &now, SizeOf which)
{
    const QString nowText = now.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"));
    // Dates as printed compare as text, as PeaZip's do: the first n
    // characters for "same", the whole for before and after.
    const auto samePrefix = [&item](const QString &other, int n) {
        return !item.modified.isEmpty() && other.size() >= n && item.modified.left(n) == other.left(n);
    };
    const auto compareDates = [&item, &current](auto compare) {
        return !item.modified.isEmpty() && !current.modified.isEmpty() && compare(item.modified.compare(current.modified));
    };
    const std::optional<quint64> size = sizeOf(item, which);
    const std::optional<quint64> currentSize = sizeOf(current, which);
    const auto inRange = [&size](quint64 above, quint64 upTo) { return size && *size > above && *size <= upTo; };
    const auto compareSizes = [&size, &currentSize](auto compare) {
        return size && currentSize && compare(*size, *currentSize);
    };
    constexpr quint64 k100K = 102400;
    constexpr quint64 k10M = 10485760;
    constexpr quint64 k100M = 104857600;

    switch (by) {
    case SelectBy::Type:
        return item.type == current.type;
    case SelectBy::FirstLetter:
        return item.name.left(1).toLower() == current.name.left(1).toLower();
    case SelectBy::FirstLetterCase:
        return item.name.left(1) == current.name.left(1);
    case SelectBy::Attributes:
        return item.attributes == current.attributes;
    case SelectBy::ThisYear:
        return samePrefix(nowText, 4);
    case SelectBy::ThisMonth:
        return samePrefix(nowText, 7);
    case SelectBy::ThisWeek:
        return !item.modified.isEmpty() && isoWeek(item.modified) == isoWeek(now.date());
    case SelectBy::Today:
        return samePrefix(nowText, 10);
    case SelectBy::ThisHour:
        return samePrefix(nowText, 13);
    case SelectBy::SameYear:
        return samePrefix(current.modified, 4);
    case SelectBy::SameMonth:
        return samePrefix(current.modified, 7);
    case SelectBy::SameWeek:
        return !item.modified.isEmpty() && !isoWeek(item.modified).isEmpty()
            && isoWeek(item.modified) == isoWeek(current.modified);
    case SelectBy::SameDay:
        return samePrefix(current.modified, 10);
    case SelectBy::SameHour:
        return samePrefix(current.modified, 13);
    case SelectBy::Newer:
        return compareDates([](int c) { return c > 0; });
    case SelectBy::NewerOrSame:
        return compareDates([](int c) { return c >= 0; });
    case SelectBy::SameDate:
        return compareDates([](int c) { return c == 0; });
    case SelectBy::OlderOrSame:
        return compareDates([](int c) { return c <= 0; });
    case SelectBy::Older:
        return compareDates([](int c) { return c < 0; });
    case SelectBy::Empty:
        return size && *size == 0;
    case SelectBy::UpTo100K:
        return size && *size <= k100K;
    case SelectBy::UpTo10M:
        return inRange(k100K, k10M);
    case SelectBy::UpTo100M:
        return inRange(k10M, k100M);
    case SelectBy::Over100M:
        return size && *size > k100M;
    // Within 10% (50%): from 0.9 (0.5) to 1.1 (1.5) times, as PeaZip.
    case SelectBy::Similar10:
        return compareSizes([](quint64 s, quint64 c) { return s * 10 >= c * 9 && s * 10 <= c * 11; });
    case SelectBy::Similar50:
        return compareSizes([](quint64 s, quint64 c) { return s * 10 >= c * 5 && s * 10 <= c * 15; });
    case SelectBy::Smaller:
        return compareSizes([](quint64 s, quint64 c) { return s < c; });
    case SelectBy::SmallerOrSame:
        return compareSizes([](quint64 s, quint64 c) { return s <= c; });
    case SelectBy::SameSize:
        return compareSizes([](quint64 s, quint64 c) { return s == c; });
    case SelectBy::LargerOrSame:
        return compareSizes([](quint64 s, quint64 c) { return s >= c; });
    case SelectBy::Larger:
        return compareSizes([](quint64 s, quint64 c) { return s > c; });
    }
    return false;
}

} // namespace

QList<bool> selectBy(const QList<SelectItem> &items, qsizetype current, SelectBy by, SelectMode mode,
                     QList<bool> selected, const QDateTime &now, SizeOf sizeOf)
{
    selected.resize(items.size(), false);
    if (current < 0 || current >= items.size())
        return selected;
    const SelectItem &like = items.at(current);
    for (qsizetype i = 0; i < items.size(); ++i) {
        const bool match = matches(items.at(i), like, by, now, sizeOf);
        switch (mode) {
        case SelectMode::Replace:
            selected[i] = match;
            break;
        case SelectMode::Add:
            selected[i] = selected.at(i) || match;
            break;
        case SelectMode::Subtract:
            selected[i] = selected.at(i) && !match;
            break;
        }
    }
    return selected;
}

QList<std::pair<int, int>> selectionRuns(const QList<bool> &selected)
{
    QList<std::pair<int, int>> runs;
    for (int row = 0; row < selected.size(); ++row) {
        if (!selected.at(row))
            continue;
        if (!runs.isEmpty() && runs.last().second == row - 1)
            runs.last().second = row;
        else
            runs.append({row, row});
    }
    return runs;
}

} // namespace ceazip::core
