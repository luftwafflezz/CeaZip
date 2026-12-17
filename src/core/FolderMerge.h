// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: moving extracted files into place
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include "core/backends/SevenZipCommand.h"

#include <QString>
#include <QStringList>

namespace ceazip::core {

// Moves what is inside from into to (made if missing), folders merging
// with folders, and other clashes settled by policy as 7-Zip's -ao
// switches settle them. from is removed once empty. Returns the paths in
// to that could not be written, or from itself when something else stayed
// there (a name that is not UTF-8); what was not moved stays in from.
QStringList mergeInto(const QString &from, const QString &to, OverwritePolicy policy);

// Everything under root (not links) without setuid, setgid or sticky
// bits, and with the umask applied, as 7-Zip extracts.
void dropUnsafeModes(const QString &root);

// PeaZip's removeintdir: when folder holds one folder alone, that one
// takes its place ("x/proj" becomes "proj" beside where x was; "proj/proj"
// becomes "proj"). Not when the name is taken there. Returns where the
// contents are now.
QString liftSingleFolder(const QString &folder);

} // namespace ceazip::core
