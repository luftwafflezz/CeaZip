// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: what CeaZip does when it starts, before showing its window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include "core/Location.h"

#include <QString>
#include <QStringList>

#include <memory>

namespace ceazip::core {
class Settings;
}

namespace ceazip::app {

class PeaZipTranslator;

// Imports a PeaZip conf.txt into settings: everything on CeaZip's first
// start, and on later starts the settings CeaZip has learnt to import since
// (see core::Settings::importVersion()), keeping values already set.
// Nothing happens when peazipConfPath is empty or cannot be read; the
// import is tried again on the next start. Returns true when it took any
// setting or the bookmarks.
bool importPeaZipSettings(core::Settings &settings, const QString &peazipConfPath);

// Saves default bookmarks (home, then each of folders that exists, without
// duplicates) when no bookmark list was ever saved; PeaZip's autobookmarks.
void ensureDefaultBookmarks(core::Settings &settings, const QString &home,
                            const QStringList &folders);

// Where the browser starts: the folder or archive named by the first
// positional command-line argument (relative to the working folder),
// through core::parseAddress(); the home folder when there is none. A
// path that does not exist also gives the home folder, and *message says
// so.
core::Target startTarget(const QStringList &positionalArguments, const core::Settings &settings,
                         QString *message);

// A translator for a language file, looked for in folders in order (see
// core::languageFolders()). Returns nothing for the built-in English
// ("default.txt") and when the file is missing or not a language file, so
// CeaZip shows English.
std::unique_ptr<PeaZipTranslator> translatorFor(const QString &languageFile,
                                                const QStringList &folders);

} // namespace ceazip::app
