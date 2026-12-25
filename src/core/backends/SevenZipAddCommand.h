// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: command lines for creating archives with 7-Zip
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (compose_archive_cl,
// setarchivecomplevel, get_new_archive_name, getarch_baseoutname)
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

#include "core/backends/SevenZipCommand.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace ceazip::core {

// The types 7-Zip writes.
// Zstd and Brotli are written by their own programs (core/backends/StreamCommand),
// Zpaq by zpaq (core/backends/ZpaqCommand), Upx (a packed executable) by
// upx (core/backends/UpxCommand), Pea by ceazip-pea (core/backends/PeaCommand).
enum class ArchiveType { SevenZip, Zip, Tar, Gzip, Bzip2, Xz, Wim, Zstd, Brotli, Zpaq, Upx, Pea };

// PeaZip's six compression levels.
enum class CompressionLevel { Store, Fastest, Fast, Normal, Maximum, Ultra };

struct SevenZipAddOptions
{
    ArchiveType type = ArchiveType::SevenZip;
    CompressionLevel level = CompressionLevel::Normal;
    // One of sevenZipMethods(type); empty, or one the type does not have,
    // means its first.
    QString method;
    bool solid = true;       // 7z only; off adds -ms=off.
    bool encrypt = false;    // The password itself goes to standard input.
    bool encryptNames = false; // 7z only (-mhe=on).
    bool zipAes = false;     // zip: AES-256, else ZipCrypto (the default).
    qint64 volumeSize = 0;   // Bytes per volume; 0 for a single file.
    // The inputs go in a tar first, and that tar in the archive (PeaZip's
    // "TAR before"); see createArchiveStages().
    bool tarBefore = false;
    bool longWindow = false; // zstd: a 2 GB window (--long=31).
    // PEA only: its keyfile, given to ceazip-pea (7z and zip get the
    // keyfile's hash in the password instead, see core::Secret).
    QString keyfile;
    // PEA: the SRIATS cascade, else EAX256, for key material PeaZip cannot
    // take in a cascade (see pea::peaCascadeFits).
    bool peaCascade = true;
    // Their exclusions (include only applies when extracting).
    Filters filters;
};

// A named set of options, kept to be used again; never with a password
// (encrypt is always false when read back).
struct CreatePreset
{
    QString name;
    SevenZipAddOptions options;
};

// Arguments for 7z (without the program) creating archive from inputs
// (absolute paths), in compose_archive_cl's order; see the design in
// docs/superpowers/specs/2026-12-09-create-archives-design.md.
QStringList sevenZipAddArguments(const QString &archive, const QStringList &inputs,
                                 const SevenZipAddOptions &options);

// Standard input for creating an encrypted archive: the password twice,
// as p7zip asks for it again to verify (7-Zip 21 and later ask once).
QByteArray sevenZipAddPasswordInput(const QString &password);

// name without a trailing extension of type's (case ignored), so "backup.zip"
// does not become "backup.zip.zip".
QString withoutArchiveExtension(const QString &name, ArchiveType type);

// The methods offered for type, default first; empty when it has no
// choice.
QStringList sevenZipMethods(ArchiveType type);
// Whether type can be encrypted (7z, zip, pea).
bool canEncrypt(ArchiveType type);
// Whether type compresses a single file (gzip, bzip2, xz, zstd, brotli, upx).
bool takesSingleFile(ArchiveType type);
// Whether a tar of the inputs can be made first: all but tar itself, and
// upx, which packs programs.
bool canTarBefore(ArchiveType type);
// Whether 7-Zip writes type (and can split it into volumes).
bool sevenZipWrites(ArchiveType type);
// Whether type can be split into volumes: 7-Zip's types, and PEA.
bool writesVolumes(ArchiveType type);
// ".7z", ".zip", ".tar", ".gz", ".bz2", ".xz", ".wim", ".zst", ".br", ".zpaq";
// none for upx (a packed program keeps its name).
QString archiveExtension(ArchiveType type);
// The same, after ".tar" when the inputs go in a tar first (".tar.zst").
QString archiveExtension(const SevenZipAddOptions &options);

// The archive's name without extension for inputs: one item's name (a
// file without its last extension, unless singleFileType keeps it whole);
// for several, the name of the folder holding them ("archive" at "/").
QString baseArchiveName(const QStringList &inputs, bool singleFileType,
                        const std::function<bool(const QString &)> &isFolder);
// path, or "name - 1.ext", "name - 2.ext"... (".tar" staying with ".ext")
// when exists() says it is taken; for split archives, the first volume
// "path.001" is checked too.
QString uniqueArchivePath(const QString &path, bool split,
                          const std::function<bool(const QString &)> &exists);

// PeaZip's volume sizes for splitting.
struct VolumePreset
{
    QString name;
    qint64 bytes = 0;
};
QList<VolumePreset> volumePresets();

} // namespace ceazip::core
