// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines and shell scripts for tasks
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// After PeaZip's script export (peach.pas, save_pj, by Giorgio Tani,
// https://github.com/peazip/PeaZip, revision a0fcc32; LGPL-3.0-or-later).
// Changed: arguments are quoted for a POSIX shell.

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
