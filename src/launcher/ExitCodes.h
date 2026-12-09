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

#pragma once

#include <QString>

namespace ceazip::launcher {

// Exit codes shared by 7-Zip and the other backends PeaZip runs.
enum ExitCode : int {
    Success = 0,
    Warning = 1,       // Non-fatal errors, e.g. files missing or locked.
    FatalError = 2,
    CommandLineError = 7,
    OutOfMemory = 8,
    CannotExecute = 127,
    StoppedByUser = 255,
};

// Message for a backend exit code. PeaZip: decode_exitcode(), with the
// texts of its default English language strings (txt_job*).
QString describeExitCode(int code);

// Message for a task the user stopped (txt_jobstopped).
QString stoppedMessage();

} // namespace ceazip::launcher
