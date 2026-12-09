// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: places the browser can show, on disk or inside an archive
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QString>

#include <functional>
#include <optional>

namespace ceazip::core {

// A folder on disk, or a folder inside an archive.
struct Location
{
    // Absolute path of the archive; empty for a folder on disk.
    QString archive;
    // On disk: an absolute, clean path. Inside an archive: a path inside
    // it, "" for its root and "a/b" for a folder (no leading or trailing
    // '/').
    QString folder;

    bool isInArchive() const { return !archive.isEmpty(); }
    friend bool operator==(const Location &, const Location &) = default;
};

Location diskLocation(const QString &folder);
Location archiveLocation(const QString &archive, const QString &folder = QString());

// The folder above; from an archive's root, the folder holding the archive.
// The parent of "/" is "/".
Location parent(const Location &location);

// What the address bar shows: the folder's path; inside an archive, the
// archive's path followed by the folder ("/home/u/a.zip/docs").
QString addressText(const Location &location);

enum class PathKind { Missing, Folder, File };
// Tells what is at an absolute path.
using PathProbe = std::function<PathKind(const QString &absolutePath)>;
// Whether a file can be browsed as an archive.
using BrowseRule = std::function<bool(const QString &filePath)>;

// Where an address leads: a place, and optionally a file in it to select.
struct Target
{
    Location location;
    QString selected; // File name in location, or empty.
};

// Reads a typed address: an absolute path, or one starting with "~" for
// homePath. The longest leading part that is a folder is a place on disk;
// a file there that canBrowse accepts is an archive, and the rest of the
// address a folder inside it; a plain file at the end gives its folder with
// the file selected. Returns nothing for relative or missing paths. Folders
// inside an archive are not checked: they are known only once it is
// listed.
std::optional<Target> parseAddress(const QString &text, const QString &homePath,
                                   const PathProbe &probe, const BrowseRule &canBrowse);

// The PathProbe for the real file system (links are followed).
PathKind probeDisk(const QString &absolutePath);

} // namespace ceazip::core
