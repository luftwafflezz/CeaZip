// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: reading PeaZip's conf.txt
//
// Translated to C++/Qt 6 from PeaZip's peach.pas and list_utils.pas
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

#include <QHash>
#include <QString>
#include <QStringView>

namespace ceazip::core {

// What was read from a PeaZip conf.txt.
struct PeaZipConfData
{
    // Why reading stopped.
    enum class Stop {
        EndOfLayout,   // Every group in PeaZipConfSchema was read.
        EndOfFile,     // The file ended first (an older PeaZip writes fewer groups).
        LabelMismatch, // A label differed: the file is laid out differently.
        CannotRead,    // The file could not be opened.
    };
    Stop stop = Stop::CannotRead;

    // Complete groups read, counting [language] (see peazipConfGroups()).
    int groupsRead = 0;
    // For LabelMismatch: the label the layout expects and the line found.
    QString expectedLabel;
    QString foundLabel;

    // Values by PeaZip's variable names (see PeaZipConfSchema.h), as text.
    QHash<QString, QString> values;

    bool contains(const QString &name) const { return values.contains(name); }
    QString value(const QString &name) const { return values.value(name); }
};

// Reads conf.txt text. PeaZip (load_conf) reads the file line by line in a
// fixed order and takes the labels on trust. Here each label is compared
// with the layout and reading stops at the first difference, so a file laid
// out differently imports less rather than importing values under the
// wrong names. A group is kept only when all its lines are present.
PeaZipConfData parsePeaZipConf(QStringView text);

// Reads a conf.txt file (UTF-8, with or without a BOM).
PeaZipConfData readPeaZipConf(const QString &path);

// PeaZip's conf.txt on Linux: $XDG_CONFIG_HOME/peazip/conf.txt, or
// ~/.config/peazip/conf.txt without XDG_CONFIG_HOME, as in load_conf. An
// empty string when there is none.
QString findPeaZipConf();

} // namespace ceazip::core
