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

namespace {

QString scriptStart(const QStringList &mustNotExist)
{
    QString script = QStringLiteral("#!/bin/sh\n# Created by CeaZip.\n");
    for (const QString &path : mustNotExist) {
        const QString quoted = shellQuoted(path);
        script += QStringLiteral("if [ -e %1 ]; then echo %1' exists already.' >&2; exit 1; fi\n")
                      .arg(quoted);
    }
    return script;
}

QString tarFolderPattern(const QString &folder)
{
    return folder + QStringLiteral("/.ceazip-tar-XXXXXX");
}

} // namespace

QString commandScript(const QString &program, const QStringList &arguments,
                      const QStringList &mustNotExist)
{
    // PeaZip's save_pj writes the command line alone; a shebang makes the
    // file runnable. A password is asked when the script runs.
    return scriptStart(mustNotExist) + commandLine(program, arguments) + QLatin1Char('\n');
}

QString tarPlaceholder(const QString &folder, const QString &tarName)
{
    return tarFolderPattern(folder) + QLatin1Char('/') + tarName;
}

QString tarBeforeScript(const QString &sevenZip, const QStringList &tarArguments,
                        const QString &program, const QStringList &arguments,
                        const QString &folder, const QString &tarName,
                        const QStringList &mustNotExist)
{
    const QString placeholder = tarPlaceholder(folder, tarName);
    auto line = [&](const QString &command, const QStringList &words) {
        QStringList quoted{shellQuoted(command)};
        for (const QString &word : words)
            quoted << (word == placeholder ? QStringLiteral("\"$tmp\"/") + shellQuoted(tarName) : shellQuoted(word));
        return quoted.join(QLatin1Char(' '));
    };
    QString script = scriptStart(mustNotExist);
    script += QStringLiteral("mkdir -p ") + shellQuoted(folder) + QStringLiteral(" || exit 1\n");
    script += QStringLiteral("tmp=$(mktemp -d ") + shellQuoted(tarFolderPattern(folder)) + QStringLiteral(") || exit 1\n");
    script += QStringLiteral("trap 'rm -rf \"$tmp\"' EXIT\ntrap 'exit 1' HUP INT TERM\n");
    // 7-Zip's 1 is a warning (a file it could not read): the tar is good.
    script += line(sevenZip, tarArguments) + QStringLiteral(" || [ $? -eq 1 ] || exit 1\n");
    return script + line(program, arguments) + QLatin1Char('\n');
}

} // namespace ceazip::core
