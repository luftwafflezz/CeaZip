// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: what CeaZip does when it starts, before showing its window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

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
// import is tried again on the next start. Returns true when it imported.
bool importPeaZipSettings(core::Settings &settings, const QString &peazipConfPath);

// A translator for a language file, looked for in folders in order (see
// core::languageFolders()). Returns nothing for the built-in English
// ("default.txt") and when the file is missing or not a language file, so
// CeaZip shows English.
std::unique_ptr<PeaZipTranslator> translatorFor(const QString &languageFile,
                                                const QStringList &folders);

} // namespace ceazip::app
