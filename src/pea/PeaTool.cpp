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
#include "pea/PeaTool.h"

#include "pea/PeaReader.h"
#include "pea/PeaWriter.h"
#include "pea/RawSplit.h"
#include "pea/FileTools.h"
#include "pea/SecureDelete.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>

#include <dirent.h>
#include <fcntl.h>
#include <QFileInfo>
#include <QTemporaryDir>

#include <functional>
#include <optional>

#include <sys/stat.h>

namespace ceazip::pea {

namespace {

// The names in folder that do not survive decoding (not UTF-8 here).
QList<QByteArray> undecodableNames(const QString &folder)
{
    QList<QByteArray> names;
    DIR *dir = ::opendir(QFile::encodeName(folder).constData());
    if (!dir)
        return names;
    while (const struct dirent *entry = ::readdir(dir)) {
        const QByteArray raw(entry->d_name);
        if (raw == "." || raw == ".." || QFile::encodeName(QFile::decodeName(raw)) == raw)
            continue;
        // Only what would be checked: files and folders, or links to files.
        struct stat st {};
        if (::fstatat(::dirfd(dir), raw.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        if (S_ISLNK(st.st_mode) && (::fstatat(::dirfd(dir), raw.constData(), &st, 0) != 0 || !S_ISREG(st.st_mode)))
            continue;
        if (S_ISREG(st.st_mode) || S_ISDIR(st.st_mode))
            names << raw;
    }
    ::closedir(dir);
    return names;
}

QString tr(const char *text)
{
    return QCoreApplication::translate("PeaTool", text);
}

QString usage()
{
    return tr("Usage: ceazip-pea UNPEA archive output|AUTONAME RESETDATE SETATTR|RESETATTR "
              "EXTRACT2DIR|EXTRACT2TEST|EXTRACT2TESTB "
              "INTERACTIVE[_REPORT] | BATCH[_REPORT]|HIDDEN[_REPORT] password keyfile | STDIN keyfile\n"
              "       ceazip-pea PEA output|AUTONAME volume-size PCOMPRESS0-3 volume-check object-check "
              "stream-check|encryption mode [password keyfile | keyfile] FROMCL inputs... | FROMFILE list\n"
              "       ceazip-pea RFS output|AUTONAME volume-size check BATCH[_REPORT]|HIDDEN[_REPORT] file\n"
              "       ceazip-pea RFJ first-volume.001 BATCH[_REPORT]|HIDDEN[_REPORT] output|AUTONAME\n"
              "       ceazip-pea CHECK HEX|LSBHEX|BASE64 algorithms...|ALL ON files-and-folders... | FROMFILE list\n"
              "       ceazip-pea COMPARE file file\n"
              "       ceazip-pea WIPE QUICK|RECYCLE|ZERO|ONE|VERY_FAST|FAST|MEDIUM|SLOW|VERY_SLOW|HEADER "
              "files-and-folders... | FROMFILE list\n");
}

// A check algorithm by PeaZip's name ("CRC32", "NOALGO"...).
std::optional<Algorithm> algorithmNamed(const QString &name)
{
    for (int code = 0; code < 0x20; ++code) {
        const std::optional<Algorithm> algorithm = algorithmFromCode(quint8(code));
        if (algorithm && algorithmName(*algorithm).compare(name, Qt::CaseInsensitive) == 0)
            return algorithm;
    }
    return std::nullopt;
}

// The archive's name without .pea or .000001.pea (unpea's in_name).
QString archiveName(const QString &archive)
{
    QString name = QFileInfo(archive).fileName();
    if (name.endsWith(QStringLiteral(".000001.pea"), Qt::CaseInsensitive))
        name.chop(11);
    else if (name.endsWith(QStringLiteral(".pea"), Qt::CaseInsensitive))
        name.chop(4);
    return name;
}

// getactualname: "name", "name - 1"... not taken in folder.
QString freeName(const QString &folder, const QString &name)
{
    QString candidate = name;
    for (int n = 1; QFileInfo::exists(QDir(folder).filePath(candidate)); ++n)
        candidate = name + QStringLiteral(" - %1").arg(n);
    return candidate;
}

void report(const PeaResult &result, const PeaToolIo &io)
{
    const PeaInfo &info = result.info;
    io.out(tr("Checks: volumes %1, stream %2, objects %3; compression %4\n")
               .arg(algorithmName(info.volumeAlgorithm),
                    info.encrypted ? info.encryption : algorithmName(info.streamAlgorithm),
                    algorithmName(info.objectAlgorithm))
               .arg(info.compression));
    int wrongVolumes = 0;
    for (int i = 0; i < result.volumesOk.size(); ++i) {
        if (result.volumesOk.at(i) == false) {
            io.out(tr("Volume %1: wrong tag\n").arg(i + 1));
            ++wrongVolumes;
        }
    }
    if (!result.volumesOk.isEmpty() && wrongVolumes == 0)
        io.out(tr("Volumes: %1, %2\n")
                   .arg(result.volumesOk.size())
                   .arg(info.volumeAlgorithm == Algorithm::None ? tr("not checked") : tr("OK")));
    if (result.streamOk)
        io.out(tr("Stream: %1\n").arg(*result.streamOk ? tr("OK") : tr("wrong tag")));
    int wrongObjects = 0;
    for (const PeaEntry &entry : result.entries) {
        if (entry.tagOk == false) {
            io.out(tr("%1: wrong tag\n").arg(entry.path));
            ++wrongObjects;
        }
    }
    io.out(tr("Objects: %1, %2\n")
               .arg(result.entries.size())
               .arg(wrongObjects > 0 ? tr("%1 wrong").arg(wrongObjects)
                    : info.objectAlgorithm == Algorithm::None ? tr("not checked")
                                                              : tr("OK")));
    if (!result.error.isEmpty())
        io.out(tr("Error: %1\n").arg(result.error));
}

int unpea(const QStringList &arguments, const PeaToolIo &io)
{
    // parse_unpea_cl
    if (arguments.size() < 7) {
        io.out(usage());
        return PeaToolUsage;
    }
    const QString archive = QFileInfo(arguments.at(1)).absoluteFilePath();
    if (!QFileInfo(archive).isFile()) {
        io.out(tr("\"%1\" does not exist.\n").arg(arguments.at(1)));
        return PeaToolUsage;
    }
    if (arguments.at(3).toUpper() != QStringLiteral("RESETDATE")) {
        io.out(tr("\"%1\" is not supported: RESETDATE is the only option for dates.\n").arg(arguments.at(3)));
        return PeaToolUsage;
    }
    const QString attributes = arguments.at(4).toUpper();
    if (attributes != QStringLiteral("SETATTR") && attributes != QStringLiteral("RESETATTR")) {
        io.out(tr("\"%1\" is not SETATTR or RESETATTR.\n").arg(arguments.at(4)));
        return PeaToolUsage;
    }
    const QString structure = arguments.at(5).toUpper();
    const bool extract = structure == QStringLiteral("EXTRACT2DIR");
    if (!extract && structure != QStringLiteral("EXTRACT2TEST") && structure != QStringLiteral("EXTRACT2TESTB")) {
        io.out(tr("\"%1\" is not EXTRACT2DIR, EXTRACT2TEST or EXTRACT2TESTB.\n").arg(arguments.at(5)));
        return PeaToolUsage;
    }
    const QString mode = arguments.at(6).toUpper();
    const bool interactive = mode == QStringLiteral("INTERACTIVE") || mode == QStringLiteral("INTERACTIVE_REPORT");
    const bool fromInput = mode == QStringLiteral("STDIN");
    const QStringList batchModes{QStringLiteral("BATCH"), QStringLiteral("BATCH_REPORT"),
                                 QStringLiteral("HIDDEN"), QStringLiteral("HIDDEN_REPORT")};
    if (!interactive && !fromInput && !batchModes.contains(mode)) {
        io.out(tr("\"%1\" is not an operation mode.\n").arg(arguments.at(6)));
        return PeaToolUsage;
    }
    if (fromInput && arguments.size() < 8) {
        io.out(tr("STDIN needs a keyfile (\"NOKEYFILE\" for none).\n"));
        return PeaToolUsage;
    }
    if (!interactive && !fromInput && arguments.size() < 9) {
        io.out(tr("%1 needs a password and a keyfile (\"default\", \"NOKEYFILE\" for none).\n").arg(mode));
        return PeaToolUsage;
    }
    // INTERACTIVE asks nothing here: an encrypted archive then needs STDIN.
    QByteArray password;
    QString keyfile;
    if (fromInput) {
        password = io.readPassword ? io.readPassword() : QByteArray();
        keyfile = arguments.at(7);
    } else if (!interactive) {
        password = arguments.at(7).toUtf8(); // As pea takes it: not recommended.
        keyfile = arguments.at(8);
    }
    if (keyfile.toUpper() == QStringLiteral("NOKEYFILE"))
        keyfile.clear();

    // evaluate_output
    QString output = arguments.at(2);
    if (output.toUpper() == QStringLiteral("AUTONAME"))
        output = QFileInfo(archive).absolutePath() + QLatin1Char('/') + archiveName(archive);
    const QFileInfo outputInfo(output);
    const QString outputFolder = outputInfo.absolutePath();
    if (extract && (!QFileInfo(outputFolder).isDir() || outputInfo.fileName().isEmpty())) {
        io.out(tr("The output folder %1 does not exist.\n").arg(outputFolder));
        return PeaToolUsage;
    }

    io.out(tr("Archive: %1\n").arg(archive));
    PeaOptions options;
    options.mode = extract ? PeaMode::Extract : PeaMode::Test;
    options.password = password;
    options.keyfile = keyfile;
    password.fill(0);
    int shown = -1;
    options.progress = [&io, &shown](qint64 done, qint64 total) {
        if (io.stopRequested && io.stopRequested())
            return false;
        const int percent = total > 0 ? int(done * 100 / total) : 0;
        if (percent != shown && percent < 100) {
            shown = percent;
            io.err(QStringLiteral("\r%1%").arg(percent, 3));
        }
        return true;
    };

    // Extracted into a hidden folder first, renamed once all is checked
    // (unpea's ".UNPEA" work folder), removed otherwise.
    std::unique_ptr<QTemporaryDir> work;
    if (extract) {
        work = std::make_unique<QTemporaryDir>(outputFolder + QStringLiteral("/.UNPEA-XXXXXX"));
        if (!work->isValid()) {
            io.out(tr("Error: no work folder could be made in %1.\n").arg(outputFolder));
            return PeaToolError;
        }
        options.outputFolder = work->path();
    }
    const PeaResult result = readPea(archive, options);
    // Its own buffer since password was wiped (which detached the copy):
    // wiped too (review finding).
    options.password.fill(0);
    if (result.stopped) {
        io.out(tr("Stopped.\n"));
        return PeaToolStopped;
    }
    report(result, io);
    if (!result.ok()) {
        io.out(extract ? tr("Errors found: nothing is extracted.\n") : tr("Errors found.\n"));
        return PeaToolError;
    }
    if (extract) {
        const QString target = QDir(outputFolder).filePath(freeName(outputFolder, outputInfo.fileName()));
        if (!QDir().rename(work->path(), target)) {
            io.out(tr("Error: %1 could not be made.\n").arg(target));
            return PeaToolError;
        }
        work->setAutoRemove(false);
        // As any folder made there: the work folder was private.
        const mode_t mask = ::umask(0);
        ::umask(mask);
        ::chmod(QFile::encodeName(target).constData(), 0777 & ~mask);
        io.out(tr("Extracted to %1\n").arg(target));
    }
    io.err(QStringLiteral("\r100%\n"));
    io.out(tr("Everything is OK.\n"));
    return PeaToolOk;
}

// What follows the mode: password and keyfile when encrypting.
struct Secret
{
    QByteArray password;
    QString keyfile;
};

// The paths of a list file, one a line (FROMFILE); none if unreadable.
std::optional<QStringList> readListFile(const QString &path, const PeaToolIo &io)
{
    QFile list(path);
    if (!list.open(QIODevice::ReadOnly | QIODevice::Text)) {
        io.out(tr("The list %1 could not be read.\n").arg(path));
        return std::nullopt;
    }
    QStringList paths;
    for (const QByteArray &line : list.readAll().split('\n')) {
        if (!line.trimmed().isEmpty())
            paths << QString::fromUtf8(line.endsWith('\r') ? line.chopped(1) : line);
    }
    return paths;
}

// Inputs given as paths, or as FROMFILE and a list. In capitals only, as
// PeaZip writes it: "fromfile" is a file of that name.
std::optional<QStringList> inputsOf(const QStringList &given, const PeaToolIo &io)
{
    if (given.size() == 2 && given.first() == QStringLiteral("FROMFILE"))
        return readListFile(given.at(1), io);
    return given;
}

int pea(const QStringList &arguments, const PeaToolIo &io)
{
    // parse_pea_cl
    if (arguments.size() < 9) {
        io.out(usage());
        return PeaToolUsage;
    }
    bool number = false;
    const qint64 volumeSize = arguments.at(2).toLongLong(&number);
    if (!number || volumeSize < 0) {
        io.out(tr("\"%1\" is not a volume size: bytes, 0 for one volume.\n").arg(arguments.at(2)));
        return PeaToolUsage;
    }
    const QString compression = arguments.at(3).toUpper();
    static const QStringList compressions{QStringLiteral("PCOMPRESS0"), QStringLiteral("PCOMPRESS1"),
                                          QStringLiteral("PCOMPRESS2"), QStringLiteral("PCOMPRESS3")};
    if (!compressions.contains(compression)) {
        io.out(tr("\"%1\" is not PCOMPRESS0, 1, 2 or 3.\n").arg(arguments.at(3)));
        return PeaToolUsage;
    }
    const std::optional<Algorithm> volumeAlgorithm = algorithmNamed(arguments.at(4));
    const std::optional<Algorithm> objectAlgorithm = algorithmNamed(arguments.at(5));
    if (!volumeAlgorithm || !objectAlgorithm) {
        io.out(tr("\"%1\" is not a check algorithm for volumes or objects.\n")
                   .arg(volumeAlgorithm ? arguments.at(5) : arguments.at(4)));
        return PeaToolUsage;
    }
    const std::optional<Algorithm> streamAlgorithm = algorithmNamed(arguments.at(6));
    // An encryption name may carry the multiplier: TRIATS3.
    QString encryption;
    int multiplier = 0;
    if (!streamAlgorithm) {
        QString name = arguments.at(6).toUpper();
        static const QStringList cascades{QStringLiteral("TRIATS"), QStringLiteral("TRITSA"), QStringLiteral("TRISAT"),
                                          QStringLiteral("SRIATS"), QStringLiteral("SRITSA"), QStringLiteral("SRISAT"),
                                          QStringLiteral("HRIATS"), QStringLiteral("HRITSA"), QStringLiteral("HRISAT")};
        if (name.size() > 6 && cascades.contains(name.left(6))) {
            bool digits = false;
            multiplier = name.mid(6).toInt(&digits);
            if (!digits || multiplier < 0 || multiplier > 255) {
                io.out(tr("\"%1\": the iteration multiplier must be 0 to 255.\n").arg(arguments.at(6)));
                return PeaToolUsage;
            }
            name = name.left(6);
        }
        if (!peaEncryptions().contains(name)) {
            io.out(tr("\"%1\" is not a stream check algorithm or an encryption.\n").arg(arguments.at(6)));
            return PeaToolUsage;
        }
        encryption = name;
    }
    // The mode, then the password and keyfile when encrypting.
    const QString mode = arguments.at(7).toUpper();
    int next = 8;
    Secret secret;
    if (!encryption.isEmpty()) {
        if (mode == QStringLiteral("STDIN") && arguments.size() > 8) {
            secret.password = io.readPassword ? io.readPassword() : QByteArray();
            secret.keyfile = arguments.at(8);
            next = 9;
        } else if (mode.startsWith(QStringLiteral("BATCH")) || mode.startsWith(QStringLiteral("HIDDEN"))) {
            if (arguments.size() < 10) {
                io.out(usage());
                return PeaToolUsage;
            }
            secret.password = arguments.at(8).toUtf8();
            secret.keyfile = arguments.at(9);
            next = 10;
        } else {
            io.out(tr("Encrypting needs a password: use STDIN (or BATCH password keyfile).\n"));
            return PeaToolUsage;
        }
        if (secret.keyfile.toUpper() == QStringLiteral("NOKEYFILE"))
            secret.keyfile.clear();
        if (secret.password.isEmpty()) {
            io.out(tr("The password is empty.\n"));
            return PeaToolUsage;
        }
    }
    // The inputs
    QStringList inputs;
    const QString method = arguments.value(next).toUpper();
    if (method == QStringLiteral("FROMCL")) {
        inputs = arguments.mid(next + 1);
    } else if (method == QStringLiteral("FROMFILE") && arguments.size() > next + 1) {
        const std::optional<QStringList> listed = readListFile(arguments.at(next + 1), io);
        if (!listed)
            return PeaToolUsage;
        inputs = *listed;
    } else {
        io.out(tr("\"%1\" is not FROMCL or FROMFILE.\n").arg(arguments.value(next)));
        return PeaToolUsage;
    }
    if (inputs.isEmpty()) {
        io.out(tr("No input given.\n"));
        return PeaToolUsage;
    }

    // evaluate_output: AUTONAME is the first input's name, beside it; taken
    // names get " - 1"...
    QString output = arguments.at(1);
    if (output.toUpper() == QStringLiteral("AUTONAME")) {
        const QFileInfo first(QDir::cleanPath(QFileInfo(inputs.first()).absoluteFilePath()));
        const QString folder = first.absolutePath();
        QString name = first.fileName();
        for (int n = 1; QFileInfo::exists(QDir(folder).filePath(name + QStringLiteral(".pea")))
                        || QFileInfo::exists(QDir(folder).filePath(name + QStringLiteral(".000001.pea")));
             ++n)
            name = first.fileName() + QStringLiteral(" - %1").arg(n);
        output = QDir(folder).filePath(name);
    }
    output = QFileInfo(output).absoluteFilePath();
    if (!QFileInfo(QFileInfo(output).absolutePath()).isDir()) {
        io.out(tr("The output folder %1 does not exist.\n").arg(QFileInfo(output).absolutePath()));
        return PeaToolUsage;
    }

    PeaWriteOptions options;
    options.archive = output;
    options.inputs = inputs;
    options.volumeSize = volumeSize;
    options.compression = compression.right(1).toInt();
    options.volumeAlgorithm = *volumeAlgorithm;
    options.objectAlgorithm = *objectAlgorithm;
    if (streamAlgorithm)
        options.streamAlgorithm = *streamAlgorithm;
    options.encryption = encryption;
    options.multiplier = multiplier;
    options.password = secret.password;
    options.keyfile = secret.keyfile;
    secret.password.fill(0);
    int shown = -1;
    options.progress = [&io, &shown](qint64 done, qint64 total) {
        if (io.stopRequested && io.stopRequested())
            return false;
        const int percent = total > 0 ? int(done * 100 / total) : 0;
        if (percent != shown && percent < 100) {
            shown = percent;
            io.err(QStringLiteral("\r%1%").arg(percent, 3));
        }
        return true;
    };
    const PeaWriteResult result = writePea(options);
    options.password.fill(0);
    if (result.stopped) {
        io.out(tr("Stopped.\n"));
        return PeaToolStopped;
    }
    for (const QString &skipped : result.skipped)
        io.out(tr("Skipped: %1\n").arg(skipped));
    if (!result.ok()) {
        io.out(tr("Error: %1\n").arg(result.error));
        io.out(tr("Nothing is written.\n"));
        return PeaToolError;
    }
    io.err(QStringLiteral("\r100%\n"));
    io.out(tr("Archive: %1\n").arg(result.volumes.first()));
    io.out(tr("Volumes: %1, objects: %2\n").arg(result.volumes.size()).arg(result.objects));
    if (!result.skipped.isEmpty()) {
        io.out(tr("Done, but %1 input(s) could not be read.\n").arg(result.skipped.size()));
        return PeaToolWarning;
    }
    io.out(tr("Everything is OK.\n"));
    return PeaToolOk;
}

// pea's modes for RFS and RFJ: there is no window to be interactive in.
bool batchMode(const QString &mode)
{
    static const QStringList modes{QStringLiteral("BATCH"), QStringLiteral("HIDDEN"), QStringLiteral("BATCH_REPORT"),
                                   QStringLiteral("HIDDEN_REPORT")};
    return modes.contains(mode.toUpper());
}

RawProgress rawProgress(const PeaToolIo &io)
{
    return [&io, last = -1](qint64 done, qint64 total) mutable {
        const int percent = total > 0 ? int(done * 100 / total) : 100;
        if (percent != last) {
            last = percent;
            io.err(QStringLiteral("\r%1%").arg(percent, 3));
        }
        return !io.stopRequested();
    };
}

// rfs: RFS output|AUTONAME volume-size check mode file
int rfs(const QStringList &arguments, const PeaToolIo &io)
{
    if (arguments.size() < 6) {
        io.out(usage());
        return PeaToolUsage;
    }
    bool number = false;
    const qint64 volumeSize = arguments.at(2).toLongLong(&number);
    if (!number || volumeSize < 0) {
        io.out(tr("\"%1\" is not a volume size: bytes, 0 for one volume.\n").arg(arguments.at(2)));
        return PeaToolUsage;
    }
    const std::optional<Algorithm> algorithm = algorithmNamed(arguments.at(3));
    if (!algorithm) {
        io.out(tr("\"%1\" is not a check algorithm for volumes.\n").arg(arguments.at(3)));
        return PeaToolUsage;
    }
    if (!batchMode(arguments.at(4))) {
        io.out(tr("\"%1\" is not BATCH or HIDDEN (with or without _REPORT).\n").arg(arguments.at(4)));
        return PeaToolUsage;
    }
    SplitOptions options;
    options.input = QFileInfo(arguments.at(5)).absoluteFilePath();
    // evaluate_output: AUTONAME is the input's own name, beside it.
    options.output = arguments.at(1).compare(QStringLiteral("AUTONAME"), Qt::CaseInsensitive) == 0
        ? options.input
        : QFileInfo(arguments.at(1)).absoluteFilePath();
    options.volumeSize = volumeSize;
    options.algorithm = *algorithm;
    options.progress = rawProgress(io);
    const SplitResult result = splitFile(options);
    if (result.stopped) {
        io.out(tr("Stopped.\n"));
        return PeaToolStopped;
    }
    if (!result.ok()) {
        io.out(tr("Error: %1\n").arg(result.error));
        return PeaToolError;
    }
    io.err(QStringLiteral("\n"));
    io.out(tr("Split: %1\n").arg(options.input));
    io.out(tr("Volumes: %1, %2.*\n").arg(result.volumes.size()).arg(options.output));
    if (!result.checkFile.isEmpty())
        io.out(tr("Checks (%1): %2\n").arg(algorithmName(*algorithm), result.checkFile));
    io.out(tr("Everything is OK.\n"));
    return PeaToolOk;
}

// rfj: RFJ first-volume mode output|AUTONAME
int rfj(const QStringList &arguments, const PeaToolIo &io)
{
    if (arguments.size() < 3 || !batchMode(arguments.at(2))) {
        if (arguments.size() >= 3)
            io.out(tr("\"%1\" is not BATCH or HIDDEN (with or without _REPORT).\n").arg(arguments.at(2)));
        io.out(usage());
        return PeaToolUsage;
    }
    JoinOptions options;
    options.firstVolume = QFileInfo(arguments.at(1)).absoluteFilePath();
    const QString output = arguments.value(3);
    if (!output.isEmpty() && output.compare(QStringLiteral("AUTONAME"), Qt::CaseInsensitive) != 0)
        options.output = QFileInfo(output).absoluteFilePath();
    options.progress = rawProgress(io);
    const JoinResult result = joinFile(options);
    if (result.stopped) {
        io.out(tr("Stopped.\n"));
        return PeaToolStopped;
    }
    if (!result.error.isEmpty()) {
        io.out(tr("Error: %1\n").arg(result.error));
        return PeaToolError;
    }
    io.err(QStringLiteral("\n"));
    io.out(tr("Joined: %1\n").arg(result.output));
    for (int volume : result.badVolumes)
        io.out(tr("Volume %1: wrong tag\n").arg(volume));
    for (int volume : result.missingVolumes)
        io.out(tr("Volume %1: missing\n").arg(volume));
    if (!result.missingVolumes.isEmpty())
        io.out(tr("The joined file is incomplete: only the volumes before the first missing one are in it.\n"));
    io.out(tr("Volumes: %1, %2\n")
               .arg(result.volumes)
               .arg(result.algorithm == Algorithm::None ? tr("not checked (no .check file)")
                    : result.badVolumes.isEmpty()       ? tr("joined ones OK (%1)").arg(algorithmName(result.algorithm))
                                                        : tr("%1 wrong").arg(result.badVolumes.size())));
    if (!result.ok())
        return PeaToolError;
    io.out(tr("Everything is OK.\n"));
    return PeaToolOk;
}

// check: CHECK mode algorithms... ON inputs...
int check(const QStringList &arguments, const PeaToolIo &io)
{
    const QString mode = arguments.value(1).toUpper();
    HashFormat format = HashFormat::Hex;
    if (mode == QStringLiteral("LSBHEX"))
        format = HashFormat::LsbHex;
    else if (mode == QStringLiteral("BASE64"))
        format = HashFormat::Base64;
    else if (mode != QStringLiteral("HEX")) {
        io.out(tr("\"%1\" is not HEX, LSBHEX or BASE64.\n").arg(arguments.value(1)));
        io.out(usage());
        return PeaToolUsage;
    }
    QList<Hash> hashes;
    std::optional<Hash> save; // pea's CRC32SAVE...: a hash file of that algorithm.
    qsizetype at = 2;
    for (; at < arguments.size() && arguments.at(at).toUpper() != QStringLiteral("ON"); ++at) {
        QString name = arguments.at(at).toUpper();
        if (name == QStringLiteral("ALL")) {
            for (Hash hash : allHashes()) {
                if (!hashes.contains(hash))
                    hashes << hash;
            }
            continue;
        }
        static const QStringList saving{QStringLiteral("CRC32SAVE"), QStringLiteral("MD5SAVE"),
                                        QStringLiteral("SHA1SAVE"), QStringLiteral("SHA256SAVE"),
                                        QStringLiteral("BLAKE2BSAVE")};
        const bool saves = saving.contains(name);
        if (saves)
            name.chop(4);
        const std::optional<Hash> hash = hashNamed(name);
        if (!hash) {
            io.out(tr("\"%1\" is not a check algorithm.\n").arg(arguments.at(at)));
            io.out(usage());
            return PeaToolUsage;
        }
        if (saves)
            save = hash;
        if (!hashes.contains(*hash))
            hashes << *hash;
    }
    if (hashes.isEmpty() || at + 1 >= arguments.size()) {
        io.out(hashes.isEmpty() ? tr("No check algorithm given.\n") : tr("No input given after ON.\n"));
        io.out(usage());
        return PeaToolUsage;
    }

    const std::optional<QStringList> inputs = inputsOf(arguments.mid(at + 1), io);
    if (!inputs)
        return PeaToolUsage;
    if (inputs->isEmpty()) {
        io.out(tr("No input given after ON.\n"));
        return PeaToolUsage;
    }

    // Regular files, below folders too, in name order. Links inside folders
    // are not followed (they can loop), and pipes and devices are not read
    // (they can wait forever); folders that cannot be listed are reported.
    QStringList files;
    QStringList unreadable;
    std::function<void(const QString &, QStringList *)> walk = [&](const QString &folder, QStringList *found) {
        const QFileInfo here(folder);
        if (!here.isReadable() || !here.isExecutable()) {
            unreadable << folder;
            io.out(tr("%1: cannot be read\n").arg(folder));
            return;
        }
        const QFileInfoList entries =
            QDir(folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &entry : entries) {
            if (entry.isSymLink()) {
                if (entry.isDir())
                    io.out(tr("%1: a link to a folder, not followed\n").arg(entry.absoluteFilePath()));
                else if (entry.isFile())
                    *found << entry.absoluteFilePath();
            } else if (entry.isDir()) {
                walk(entry.absoluteFilePath(), found);
            } else if (entry.isFile()) {
                *found << entry.absoluteFilePath();
            }
        }
        // Names that are not valid in this locale, which Qt leaves out of
        // its listing: reported, not passed over.
        for (const QByteArray &raw : undecodableNames(folder)) {
            const QString shown = folder + QLatin1Char('/') + QString::fromLatin1(raw);
            unreadable << shown;
            io.out(tr("%1: its name cannot be read in this locale, not checked\n").arg(shown));
        }
    };
    for (const QString &input : *inputs) {
        const QFileInfo info(input);
        if (info.isDir()) {
            // A folder given, or a link to one, is read.
            QStringList found;
            walk(info.absoluteFilePath(), &found);
            found.sort();
            files << found;
        } else if (info.isFile()) {
            files << info.absoluteFilePath();
        } else {
            unreadable << input;
            io.out(tr("%1: cannot be read\n").arg(input));
        }
    }

    const QString folder = QFileInfo(inputs->first()).absolutePath();
    QByteArray saved;
    qint64 total = 0;
    for (const QString &file : std::as_const(files))
        total += QFileInfo(file).size();
    qint64 before = 0;
    int hashed = 0;
    for (const QString &file : std::as_const(files)) {
        const qint64 size = QFileInfo(file).size();
        QString error;
        const std::optional<QStringList> values =
            hashFile(file, hashes, format, [&io, before, total, last = -1](qint64 done, qint64) mutable {
                const int percent = total > 0 ? int((before + done) * 100 / total) : 100;
                if (percent != last) {
                    last = percent;
                    io.err(QStringLiteral("\r%1%").arg(percent, 3));
                }
                return !io.stopRequested();
            }, &error);
        before += size;
        if (!values && error.isEmpty()) {
            io.out(tr("Stopped.\n"));
            return PeaToolStopped;
        }
        if (!values) {
            unreadable << file;
            io.out(tr("%1: %2\n").arg(file, error));
            continue;
        }
        ++hashed;
        io.out(tr("%1 (%2 bytes)\n").arg(file).arg(size));
        for (int i = 0; i < hashes.size(); ++i)
            io.out(QStringLiteral("  %1: %2\n").arg(hashName(hashes.at(i)), values->at(i)));
        if (save) {
            const QString value = values->at(int(hashes.indexOf(*save)));
            const QByteArray name = QDir(folder).relativeFilePath(file).toUtf8();
            // save_hashfn: CRC32 with the size, the others as sum files.
            saved += *save == Hash::Crc32 ? value.toLatin1() + ' ' + QByteArray::number(size) + ' ' + name + '\n'
                                          : value.toLatin1() + "  " + name + '\n';
        }
    }
    io.err(QStringLiteral("\n"));
    if (save && hashed > 0) {
        // pea writes SHA256.txt...; one there is kept: "SHA256 - 1.txt".
        // A dangling link counts as taken: it is someone's.
        auto taken = [](const QString &candidate) {
            const QFileInfo info(candidate);
            return info.exists() || info.isSymLink();
        };
        QString path = QDir(folder).filePath(hashName(*save) + QStringLiteral(".txt"));
        for (int n = 1; taken(path); ++n)
            path = QDir(folder).filePath(hashName(*save) + QStringLiteral(" - %1.txt").arg(n));
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            io.out(tr("Error: cannot write %1: %2\n").arg(path, out.errorString()));
            return PeaToolError;
        }
        if (out.write(saved) != saved.size() || !out.flush()) {
            io.out(tr("Error: cannot write %1: %2\n").arg(path, out.errorString()));
            out.remove(); // Made here: only this one is removed.
            return PeaToolError;
        }
        io.out(tr("Saved: %1\n").arg(path));
    }
    io.out(tr("Files: %1\n").arg(hashed));
    if (!unreadable.isEmpty()) {
        io.out(tr("Could not be read: %1\n").arg(unreadable.size()));
        return hashed > 0 ? PeaToolWarning : PeaToolError;
    }
    io.out(tr("Everything is OK.\n"));
    return PeaToolOk;
}

// compare: COMPARE a b
int compare(const QStringList &arguments, const PeaToolIo &io)
{
    if (arguments.size() < 3) {
        io.out(usage());
        return PeaToolUsage;
    }
    const QString a = QFileInfo(arguments.at(1)).absoluteFilePath();
    const QString b = QFileInfo(arguments.at(2)).absoluteFilePath();
    const CompareResult result = compareFiles(a, b, rawProgress(io));
    if (result.stopped) {
        io.out(tr("Stopped.\n"));
        return PeaToolStopped;
    }
    if (!result.error.isEmpty()) {
        io.out(tr("Error: %1\n").arg(result.error));
        return PeaToolError;
    }
    io.err(QStringLiteral("\n"));
    io.out(tr("Compared %1\n     and %2\n").arg(a, b));
    if (result.identical()) {
        io.out(tr("The files are identical (%1 bytes).\n").arg(result.sizeA));
        return PeaToolOk;
    }
    io.out(tr("The files differ.\n"));
    if (result.differences > 0)
        io.out(tr("%1%2 different byte(s), first at byte %3.\n")
                   .arg(result.countStopped ? tr("At least ") : QString())
                   .arg(result.differences)
                   .arg(result.firstDifference + 1)); // Counted from 1, as PeaZip and cmp.
    if (result.sizeA != result.sizeB)
        io.out(tr("The sizes differ: %1 and %2 bytes%3.\n")
                   .arg(result.sizeA)
                   .arg(result.sizeB)
                   .arg(result.differences == 0 ? tr("; the shorter is the start of the longer") : QString()));
    return PeaToolOk;
}

// wipe: WIPE level inputs...
int wipeFiles(const QStringList &arguments, const PeaToolIo &io)
{
    const std::optional<WipeLevel> level = wipeLevelNamed(arguments.value(1));
    if (!level || arguments.size() < 3) {
        if (!level && arguments.size() >= 2)
            io.out(tr("\"%1\" is not a level of WIPE.\n").arg(arguments.at(1)));
        io.out(usage());
        return PeaToolUsage;
    }
    const std::optional<QStringList> inputs = inputsOf(arguments.mid(2), io);
    if (!inputs)
        return PeaToolUsage;
    const WipeResult result = wipe(*inputs, *level, rawProgress(io));
    io.err(QStringLiteral("\n"));
    for (const QString &failed : result.failed)
        io.out(tr("Not deleted: %1\n").arg(failed));
    io.out(tr("Deleted: %1 file(s), %2 folder(s)\n").arg(result.files).arg(result.folders));
    if (result.stopped) {
        io.out(tr("Stopped.\n"));
        return PeaToolStopped;
    }
    if (!result.failed.isEmpty())
        return result.files + result.folders > 0 ? PeaToolWarning : PeaToolError;
    io.out(tr("Everything is OK.\n"));
    return PeaToolOk;
}

} // namespace

int runPeaTool(const QStringList &arguments, const PeaToolIo &io)
{
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("UNPEA"))
        return unpea(arguments, io);
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("PEA"))
        return pea(arguments, io);
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("RFS"))
        return rfs(arguments, io);
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("RFJ"))
        return rfj(arguments, io);
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("CHECK"))
        return check(arguments, io);
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("COMPARE"))
        return compare(arguments, io);
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("WIPE"))
        return wipeFiles(arguments, io);
    io.out(usage());
    return PeaToolUsage;
}

} // namespace ceazip::pea
