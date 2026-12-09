// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: what CeaZip does when it starts, before showing its window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "Startup.h"

#include "PeaZipTranslator.h"

#include "core/Bookmarks.h"
#include "core/FileTypes.h"
#include "core/LanguageFile.h"
#include "core/PeaZipConf.h"
#include "core/Settings.h"

#include <QCoreApplication>
#include <QDateTime>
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
    const int imported = settings.importVersion();
    int taken = settings.importPeaZipConf(data, peazipConfPath);
    // Bookmarks (version 3) live beside conf.txt; taken only when CeaZip
    // has no list of its own. A file that cannot be read is not an empty
    // list: it is skipped, and the default bookmarks fill in.
    const QString bookmarksFile = QFileInfo(peazipConfPath).dir().filePath(QStringLiteral("bookmarks.txt"));
    if (imported < 3 && !settings.hasBookmarks() && QFileInfo::exists(bookmarksFile)) {
        const std::optional<QList<core::Bookmark>> bookmarks = core::readPeaZipBookmarks(
            bookmarksFile, core::probeDisk, [&settings](const QString &path) {
                return core::canBrowse(path, settings.browsePackages());
            });
        if (bookmarks) {
            settings.setBookmarks(*bookmarks);
            ++taken;
        }
    }
    settings.sync();
    return taken > 0;
}

void ensureDefaultBookmarks(core::Settings &settings, const QString &home,
                            const QStringList &folders)
{
    if (settings.hasBookmarks())
        return;
    QList<core::Bookmark> list;
    const QDateTime now = QDateTime::currentDateTime();
    for (const QString &folder : QStringList{home} + folders) {
        if (!folder.isEmpty() && QFileInfo(folder).isDir()) {
            core::Bookmark bookmark;
            bookmark.location = core::diskLocation(folder);
            core::addBookmark(list, bookmark, now);
        }
    }
    settings.setBookmarks(list);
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
