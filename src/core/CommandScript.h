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

#pragma once

#include <QString>
#include <QStringList>

namespace ceazip::core {

// argument as a POSIX shell word: unchanged when it holds only safe
// characters, else in single quotes ('\'' for a quote inside).
QString shellQuoted(const QString &argument);
// program and arguments as one shell command line.
QString commandLine(const QString &program, const QStringList &arguments);
// A /bin/sh script running that command line; it stops without running
// it when any of mustNotExist exists (an archive its first run made).
QString commandScript(const QString &program, const QStringList &arguments,
                      const QStringList &mustNotExist);

} // namespace ceazip::core
