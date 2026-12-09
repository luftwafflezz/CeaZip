// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: what CeaZip does when it starts, before showing its window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "Startup.h"

#include "PeaZipTranslator.h"

#include "core/FileTypes.h"
#include "core/LanguageFile.h"
#include "core/PeaZipConf.h"
#include "core/Settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace ceazip::app {

bool importPeaZipSettings(core::Settings &settings, const QString &peazipConfPath)
{
    if (peazipConfPath.isEmpty() || settings.importVersion() >= core::Settings::kImportVersion)
        return false;
    const core::PeaZipConfData data = core::readPeaZipConf(peazipConfPath);
    if (data.stop == core::PeaZipConfData::Stop::CannotRead)
        return false;
    settings.importPeaZipConf(data, peazipConfPath);
    settings.sync();
    return true;
}

core::Target startTarget(const QStringList &positionalArguments, const core::Settings &settings,
                         QString *message)
{
    const core::Target home{core::diskLocation(QDir::homePath()), QString()};
    if (positionalArguments.isEmpty())
        return home;
    const QString given = positionalArguments.first();
    const std::optional<core::Target> target = core::parseAddress(
        QFileInfo(given).absoluteFilePath(), QDir::homePath(), core::probeDisk,
        [&settings](const QString &path) {
            return core::canBrowse(path, settings.browsePackages());
        });
    if (target)
        return *target;
    if (message)
        *message = QCoreApplication::translate("Startup", "%1 was not found.").arg(given);
    return home;
}

std::unique_ptr<PeaZipTranslator> translatorFor(const QString &languageFile,
                                                const QStringList &folders)
{
    if (languageFile == QStringLiteral("default.txt"))
        return nullptr;
    // As in core::findLanguageFiles(): the first folder where the file is
    // a language file.
    for (const QString &folder : folders) {
        const QString path = QDir(folder).filePath(languageFile);
        if (!QFileInfo(path).isFile())
            continue;
        if (const auto file = core::readLanguageFile(path))
            return PeaZipTranslator::fromLanguageFile(*file);
    }
    return nullptr;
}

} // namespace ceazip::app
