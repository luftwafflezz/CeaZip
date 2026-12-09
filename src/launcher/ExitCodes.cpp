// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: backend exit codes and their meaning
//
// Translated to C++/Qt 6 from PeaZip's unitgwrap.pas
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

#include "launcher/ExitCodes.h"

#include <QCoreApplication>

namespace ceazip::launcher {

QString describeExitCode(int code)
{
    const char *context = "ceazip::launcher::ExitCodes";
    switch (code) {
    case Success:
        return QCoreApplication::translate(context, "Task successfully completed");
    case Warning:
        return QCoreApplication::translate(
            context, "1: Warning, non fatal error(s); i.e. some files missing or locked");
    case FatalError:
        return QCoreApplication::translate(context, "2: Fatal error occurred");
    case CommandLineError:
        return QCoreApplication::translate(context, "7: Error, got incorrect command line");
    case OutOfMemory:
        return QCoreApplication::translate(context,
                                           "8: Error, not enough memory for requested operation");
    case CannotExecute:
        return QCoreApplication::translate(context, "127: Cannot execute requested operation");
    case StoppedByUser:
        return QCoreApplication::translate(context, "255: Task halted by the user");
    default:
        return QString::number(code)
            + QCoreApplication::translate(context, ": Unknown error encountered");
    }
}

QString stoppedMessage()
{
    return QCoreApplication::translate("ceazip::launcher::ExitCodes",
                                       "Task halted by the user; you can inspect the partial "
                                       "outcome in the output folder.");
}

} // namespace ceazip::launcher
