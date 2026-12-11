// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the ceazip-pea command (UNPEA): PeaZip's pea arguments
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (parse_unpea_cl, unpea_procedure, evaluate_output, getactualname)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-10. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>

namespace ceazip::pea {

// Exit codes, as 7-Zip's, so CeaZip's task window reads them alike.
enum PeaToolExit : int {
    PeaToolOk = 0,
    PeaToolWarning = 1, // Done, but some inputs were skipped.
    PeaToolError = 2, // Not read to the end, or something checked failed.
    PeaToolUsage = 7, // Bad command line.
    PeaToolStopped = 255,
};

struct PeaToolIo
{
    std::function<void(const QString &)> out; // Report, errors and usage.
    std::function<void(const QString &)> err; // Progress only ("\r 42%").
    std::function<bool()> stopRequested;
    // STDIN mode: the password, read from standard input.
    std::function<QByteArray()> readPassword;
};

// Runs ceazip-pea with its arguments (without the program name):
//   UNPEA archive output RESETDATE SETATTR|RESETATTR
//         EXTRACT2DIR|EXTRACT2TEST|EXTRACT2TESTB
//         INTERACTIVE[_REPORT] | BATCH[_REPORT]|HIDDEN[_REPORT] password keyfile
//         | STDIN keyfile
// STDIN, CeaZip's own, reads the password from standard input (one line),
// so it is not on the command line where other users can see it. keyfile
// is NOKEYFILE for none.
// output is the folder to make (its name gets " - 1"... if taken), or
// AUTONAME for the archive's name beside it.
//   RFS output|AUTONAME volume-size check BATCH[_REPORT]|HIDDEN[_REPORT] file
//   RFJ first-volume.001 BATCH[_REPORT]|HIDDEN[_REPORT] output|AUTONAME
// split and join files as pea's (see RawSplit.h).
//   CHECK HEX|LSBHEX|BASE64 algorithms...|ALL ON files-and-folders...
//   COMPARE file file
// hash and compare files as pea's (see FileTools.h).
//   WIPE level files-and-folders...
// deletes or secure deletes them as pea's (see SecureDelete.h).
int runPeaTool(const QStringList &arguments, const PeaToolIo &io);

} // namespace ceazip::pea
