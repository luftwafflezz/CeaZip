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

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

#include <optional>
#include <utility>

namespace ceazip::core {

// What selecting by compares of a listed item (on the disk or in an
// archive).
struct SelectItem
{
    QString name;
    QString type; // As the Type column shows it ("Folder" for folders).
    bool folder = false;
    std::optional<quint64> size;
    std::optional<quint64> packed;
    QString modified; // "YYYY-MM-DD hh:mm:ss"; empty when unknown.
    QString attributes;
};

// PeaZip's Select... choices, in its order: like the current item, dates
// against now or against the current item, sizes in fixed ranges or
// against the current item's.
enum class SelectBy {
    Type,
    FirstLetter, // Either case.
    FirstLetterCase,
    Attributes,
    ThisYear,
    ThisMonth,
    ThisWeek, // ISO weeks, Monday to Sunday.
    Today,
    ThisHour,
    SameYear,
    SameMonth,
    SameWeek,
    SameDay,
    SameHour,
    Newer,
    NewerOrSame,
    SameDate,
    OlderOrSame,
    Older,
    Empty,
    UpTo100K, // Up to 100 KiB.
    UpTo10M, // Over 100 KiB, up to 10 MiB.
    UpTo100M, // Over 10 MiB, up to 100 MiB.
    Over100M,
    Similar10, // Within 10% of the current item's.
    Similar50,
    Smaller,
    SmallerOrSame,
    SameSize,
    LargerOrSame,
    Larger,
};

// Select only what matches, add it to the selection, or take it out.
enum class SelectMode { Replace, Add, Subtract };

// Which size the size choices compare.
enum class SizeOf { Size, Packed };

// selected after selecting by in mode, the current item being
// items[current] (nothing changes without one). Items without a date or a
// size, and folders for sizes, never match.
QList<bool> selectBy(const QList<SelectItem> &items, qsizetype current, SelectBy by, SelectMode mode,
                     QList<bool> selected, const QDateTime &now, SizeOf sizeOf = SizeOf::Size);

// The runs of true in selected, as [first, last] row pairs: one
// selection range each.
QList<std::pair<int, int>> selectionRuns(const QList<bool> &selected);

} // namespace ceazip::core
