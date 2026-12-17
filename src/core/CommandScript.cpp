// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines and shell scripts for tasks
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (save_pj, the script
// export) (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// Changed: arguments are quoted for a POSIX shell.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at your
// option) any later version. See LICENSE and NOTICE for details.

#include "CommandScript.h"

#include <algorithm>

namespace ceazip::core {

QString shellQuoted(const QString &argument)
{
    auto safe = [](QChar c) {
        return (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
            || (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
            || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            || QStringView(u"_@%+=:,./-").contains(c);
    };
    if (!argument.isEmpty() && std::all_of(argument.cbegin(), argument.cend(), safe))
        return argument;
    QString quoted = argument;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + quoted + QLatin1Char('\'');
}

QString commandLine(const QString &program, const QStringList &arguments)
{
    QStringList words{shellQuoted(program)};
    for (const QString &argument : arguments)
        words << shellQuoted(argument);
    return words.join(QLatin1Char(' '));
}

QString commandScript(const QString &program, const QStringList &arguments,
                      const QStringList &mustNotExist)
{
    // PeaZip's save_pj writes the command line alone; a shebang makes the
    // file runnable. A password is asked when the script runs.
    QString script = QStringLiteral("#!/bin/sh\n# Created by CeaZip.\n");
    for (const QString &path : mustNotExist) {
        const QString quoted = shellQuoted(path);
        script += QStringLiteral("if [ -e %1 ]; then echo %1' exists already.' >&2; exit 1; fi\n")
                      .arg(quoted);
    }
    return script + commandLine(program, arguments) + QLatin1Char('\n');
}

} // namespace ceazip::core
