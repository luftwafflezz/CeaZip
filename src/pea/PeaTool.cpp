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

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <sys/stat.h>

namespace ceazip::pea {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("PeaTool", text);
}

QString usage()
{
    return tr("Usage: ceazip-pea UNPEA archive output|AUTONAME RESETDATE SETATTR|RESETATTR "
              "EXTRACT2DIR|EXTRACT2TEST|EXTRACT2TESTB "
              "INTERACTIVE[_REPORT] | BATCH[_REPORT]|HIDDEN[_REPORT] password keyfile\n");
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

} // namespace

int runPeaTool(const QStringList &arguments, const PeaToolIo &io)
{
    if (!arguments.isEmpty() && arguments.first().toUpper() == QStringLiteral("UNPEA"))
        return unpea(arguments, io);
    io.out(usage());
    return PeaToolUsage;
}

} // namespace ceazip::pea
