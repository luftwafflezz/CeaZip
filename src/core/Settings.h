// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: CeaZip's settings
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include "core/backends/SevenZipCommand.h"

#include <QString>

#include <memory>

class QSettings;

namespace ceazip::core {

struct PeaZipConfData;

// CeaZip's own settings, kept with QSettings: by default in
// ~/.config/CeaZip/CeaZip.conf. Values that are missing or not valid read
// as their defaults.
enum class ArchiveView { Browse, Flat };

class Settings
{
public:
    // The user's settings file.
    Settings();
    // A settings file at path (INI format), for tests and tools.
    explicit Settings(const QString &path);
    ~Settings();

    Settings(const Settings &) = delete;
    Settings &operator=(const Settings &) = delete;

    // True while nothing has been saved: CeaZip's first start.
    bool isNew() const;

    // Language file name, as PeaZip stores it ("it.txt"). "default.txt",
    // the default, is the built-in English.
    QString languageFile() const;
    void setLanguageFile(const QString &fileName);

    // What extraction does with files that already exist. Stored as
    // PeaZip's extopt7z number (0 skip, 1 rename extracted, 2 rename
    // existing, 3 overwrite).
    OverwritePolicy overwritePolicy() const;
    void setOverwritePolicy(OverwritePolicy policy);

    // Whether packages and disk images (deb, iso...) are browsed as
    // archives; PeaZip's forcebrowse. On by default.
    bool browsePackages() const;
    void setBrowsePackages(bool browse);

    // How the inside of an archive is shown: one folder at a time, or every
    // item with its full path. Browse by default.
    ArchiveView archiveView() const;
    void setArchiveView(ArchiveView view);

    // True once a PeaZip conf.txt has been imported.
    bool peazipImported() const;

    // Which PeaZip settings have been imported: 0 none, 1 the language and
    // the overwrite policy (also for imports recorded before versions
    // existed), 2 also browsePackages and archiveView. Each version that
    // imports more settings raises kImportVersion.
    int importVersion() const;
    static constexpr int kImportVersion = 2;

    // Takes the settings CeaZip has from a PeaZip conf.txt and records the
    // import (sourcePath, the time, kImportVersion). Only settings newer
    // than importVersion() are taken, and only those CeaZip has no value
    // for yet; values that are missing or not valid are skipped.
    void importPeaZipConf(const PeaZipConfData &data, const QString &sourcePath);

    // Writes pending changes to the file.
    void sync();

    QString fileName() const;

private:
    std::unique_ptr<QSettings> m_settings;
};

} // namespace ceazip::core
