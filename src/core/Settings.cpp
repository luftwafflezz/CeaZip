// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: CeaZip's settings
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Settings.h"

#include "core/AppInfo.h"
#include "core/PeaZipConf.h"

#include <QDateTime>
#include <QDir>
#include <QSettings>

#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace ceazip::core {

namespace {

const QString kLanguageFile = QStringLiteral("language/file");
const QString kOverwritePolicy = QStringLiteral("extract/overwritePolicy");
const QString kImportSource = QStringLiteral("import/peazipConf");
const QString kImportDate = QStringLiteral("import/date");
const QString kImportVersionKey = QStringLiteral("import/version");
const QString kBrowsePackages = QStringLiteral("browse/packages");
const QString kArchiveView = QStringLiteral("browse/archiveView");
const QString kBrowse = QStringLiteral("browse");
const QString kFlat = QStringLiteral("flat");
const QString kTheme = QStringLiteral("appearance/theme");
const QString kShowToolBar = QStringLiteral("appearance/toolBar");
const QString kShowNavigationBar = QStringLiteral("appearance/navigationBar");
const QString kShowSidePanel = QStringLiteral("appearance/sidePanel");
const QString kShowStatusBar = QStringLiteral("appearance/statusBar");
const QString kWindowGeometry = QStringLiteral("window/geometry");
const QString kBookmarks = QStringLiteral("bookmarks");
const QString kRecentArchives = QStringLiteral("history/archives");
const QString kRecentFolders = QStringLiteral("history/folders");
const QString kSaveHistory = QStringLiteral("history/save");

// PeaZip's srec1..8 or srecf1..8: absolute paths, in order.
std::optional<QVariant> recentPaths(const PeaZipConfData &data, const QString &prefix)
{
    QStringList paths;
    for (int i = 1; i <= 8; ++i) {
        const QString path = data.value(prefix + QString::number(i));
        if (path.startsWith(QLatin1Char('/')))
            paths << QDir::cleanPath(path);
    }
    if (paths.isEmpty())
        return std::nullopt;
    return paths;
}

const QString kEnglish = QStringLiteral("default.txt");

// PeaZip's extopt7z numbers (see compose_un7z_cl in peach.pas).
std::optional<OverwritePolicy> policyFromNumber(const QString &text)
{
    bool ok = false;
    const int number = text.toInt(&ok);
    if (!ok)
        return std::nullopt;
    switch (number) {
    case 0:
        return OverwritePolicy::Skip;
    case 1:
        return OverwritePolicy::RenameExtracted;
    case 2:
        return OverwritePolicy::RenameExisting;
    case 3:
        return OverwritePolicy::Overwrite;
    default:
        return std::nullopt;
    }
}

int numberFromPolicy(OverwritePolicy policy)
{
    switch (policy) {
    case OverwritePolicy::Skip:
        return 0;
    case OverwritePolicy::RenameExtracted:
        return 1;
    case OverwritePolicy::RenameExisting:
        return 2;
    case OverwritePolicy::Overwrite:
        return 3;
    }
    return 0;
}

// PeaZip stores a file name in its lang folder, never a path.
bool isLanguageFileName(const QString &name)
{
    return !name.isEmpty() && !name.contains(QLatin1Char('/')) && name != QStringLiteral(".")
        && name != QStringLiteral("..");
}

// A setting taken from PeaZip's conf.txt: CeaZip's key, the import
// version that first took it, and its value from the conf (nothing when
// missing or not valid).
struct ImportedSetting
{
    QString key;
    int version;
    std::optional<QVariant> (*value)(const PeaZipConfData &data);
};

const ImportedSetting kImportedSettings[] = {
    {kLanguageFile, 1,
     [](const PeaZipConfData &data) -> std::optional<QVariant> {
         const QString language = data.value(QStringLiteral("lang_file"));
         if (!isLanguageFileName(language))
             return std::nullopt;
         return language;
     }},
    {kOverwritePolicy, 1,
     [](const PeaZipConfData &data) -> std::optional<QVariant> {
         const auto policy = policyFromNumber(data.value(QStringLiteral("extopt7z")));
         if (!policy)
             return std::nullopt;
         return numberFromPolicy(*policy);
     }},
    {kBrowsePackages, 2,
     [](const PeaZipConfData &data) -> std::optional<QVariant> {
         const QString forcebrowse = data.value(QStringLiteral("forcebrowse"));
         if (forcebrowse == QStringLiteral("1"))
             return true;
         if (forcebrowse == QStringLiteral("0"))
             return false;
         return std::nullopt;
     }},
    {kArchiveView, 2,
     [](const PeaZipConfData &data) -> std::optional<QVariant> {
         // 0 browser, 1 flat; 20 and 21: the last used, which was browser
         // or flat.
         const QString style = data.value(QStringLiteral("browserstyle"));
         if (style == QStringLiteral("0") || style == QStringLiteral("20"))
             return kBrowse;
         if (style == QStringLiteral("1") || style == QStringLiteral("21"))
             return kFlat;
         return std::nullopt;
     }},
    {kRecentArchives, 3,
     [](const PeaZipConfData &data) { return recentPaths(data, QStringLiteral("srec")); }},
    {kRecentFolders, 3,
     [](const PeaZipConfData &data) { return recentPaths(data, QStringLiteral("srecf")); }},
    {kSaveHistory, 3,
     [](const PeaZipConfData &data) -> std::optional<QVariant> {
         const QString save = data.value(QStringLiteral("savehistory"));
         if (save == QStringLiteral("1"))
             return true;
         if (save == QStringLiteral("0"))
             return false;
         return std::nullopt;
     }},
};

} // namespace

Settings::Settings()
    : m_settings(std::make_unique<QSettings>(QSettings::NativeFormat, QSettings::UserScope,
                                             organizationName(), applicationName()))
{
}

Settings::Settings(const QString &path)
    : m_settings(std::make_unique<QSettings>(path, QSettings::IniFormat))
{
}

Settings::~Settings() = default;

bool Settings::isNew() const
{
    return m_settings->allKeys().isEmpty();
}

QString Settings::languageFile() const
{
    const QString name = m_settings->value(kLanguageFile).toString();
    return isLanguageFileName(name) ? name : kEnglish;
}

void Settings::setLanguageFile(const QString &fileName)
{
    m_settings->setValue(kLanguageFile, fileName);
}

OverwritePolicy Settings::overwritePolicy() const
{
    return policyFromNumber(m_settings->value(kOverwritePolicy).toString())
        .value_or(OverwritePolicy::Skip);
}

void Settings::setOverwritePolicy(OverwritePolicy policy)
{
    m_settings->setValue(kOverwritePolicy, numberFromPolicy(policy));
}

bool Settings::browsePackages() const
{
    return m_settings->value(kBrowsePackages, true).toBool();
}

void Settings::setBrowsePackages(bool browse)
{
    m_settings->setValue(kBrowsePackages, browse);
}

ArchiveView Settings::archiveView() const
{
    return m_settings->value(kArchiveView).toString() == kFlat ? ArchiveView::Flat
                                                                : ArchiveView::Browse;
}

void Settings::setArchiveView(ArchiveView view)
{
    m_settings->setValue(kArchiveView, view == ArchiveView::Flat ? kFlat : kBrowse);
}

Theme Settings::theme() const
{
    const QString theme = m_settings->value(kTheme).toString();
    if (theme == QStringLiteral("light"))
        return Theme::Light;
    if (theme == QStringLiteral("dark"))
        return Theme::Dark;
    return Theme::System;
}

void Settings::setTheme(Theme theme)
{
    m_settings->setValue(kTheme, theme == Theme::Light  ? QStringLiteral("light")
                                 : theme == Theme::Dark ? QStringLiteral("dark")
                                                        : QStringLiteral("system"));
}

Layout Settings::layout() const
{
    Layout layout;
    layout.toolBar = m_settings->value(kShowToolBar, true).toBool();
    layout.navigationBar = m_settings->value(kShowNavigationBar, true).toBool();
    layout.sidePanel = m_settings->value(kShowSidePanel, true).toBool();
    layout.statusBar = m_settings->value(kShowStatusBar, true).toBool();
    return layout;
}

void Settings::setLayout(const Layout &layout)
{
    m_settings->setValue(kShowToolBar, layout.toolBar);
    m_settings->setValue(kShowNavigationBar, layout.navigationBar);
    m_settings->setValue(kShowSidePanel, layout.sidePanel);
    m_settings->setValue(kShowStatusBar, layout.statusBar);
}

QByteArray Settings::windowGeometry() const
{
    return m_settings->value(kWindowGeometry).toByteArray();
}

void Settings::setWindowGeometry(const QByteArray &geometry)
{
    m_settings->setValue(kWindowGeometry, geometry);
}

int Settings::importVersion() const
{
    if (m_settings->contains(kImportVersionKey))
        return m_settings->value(kImportVersionKey).toInt();
    // Imports from before versions were recorded.
    return m_settings->contains(kImportSource) ? 1 : 0;
}

QList<Bookmark> Settings::bookmarks() const
{
    QList<Bookmark> list;
    const int size = m_settings->beginReadArray(kBookmarks);
    for (int i = 0; i < size; ++i) {
        m_settings->setArrayIndex(i);
        const QString archive = m_settings->value(QStringLiteral("archive")).toString();
        const QString folder = m_settings->value(QStringLiteral("folder")).toString();
        if (archive.isEmpty() && !folder.startsWith(QLatin1Char('/')))
            continue;
        Bookmark bookmark;
        bookmark.location = archive.isEmpty() ? diskLocation(folder) : archiveLocation(archive, folder);
        bookmark.flat = m_settings->value(QStringLiteral("flat")).toBool();
        bookmark.description = m_settings->value(QStringLiteral("description")).toString();
        bookmark.uses = m_settings->value(QStringLiteral("uses")).toInt();
        bookmark.lastUsed = QDateTime::fromString(m_settings->value(QStringLiteral("lastUsed")).toString(),
                                                  Qt::ISODate);
        bookmark.created = QDateTime::fromString(m_settings->value(QStringLiteral("created")).toString(),
                                                 Qt::ISODate);
        list << bookmark;
    }
    m_settings->endArray();
    return list;
}

void Settings::setBookmarks(const QList<Bookmark> &bookmarks)
{
    m_settings->remove(kBookmarks);
    m_settings->beginWriteArray(kBookmarks, int(bookmarks.size()));
    for (int i = 0; i < bookmarks.size(); ++i) {
        const Bookmark &bookmark = bookmarks.at(i);
        m_settings->setArrayIndex(i);
        m_settings->setValue(QStringLiteral("archive"), bookmark.location.archive);
        m_settings->setValue(QStringLiteral("folder"), bookmark.location.folder);
        m_settings->setValue(QStringLiteral("flat"), bookmark.flat);
        m_settings->setValue(QStringLiteral("description"), bookmark.description);
        m_settings->setValue(QStringLiteral("uses"), bookmark.uses);
        m_settings->setValue(QStringLiteral("lastUsed"), bookmark.lastUsed.toString(Qt::ISODate));
        m_settings->setValue(QStringLiteral("created"), bookmark.created.toString(Qt::ISODate));
    }
    m_settings->endArray();
}

bool Settings::hasBookmarks() const
{
    return m_settings->contains(kBookmarks + QStringLiteral("/size"));
}

QStringList Settings::recentArchives() const
{
    return m_settings->value(kRecentArchives).toStringList();
}

void Settings::setRecentArchives(const QStringList &paths)
{
    m_settings->setValue(kRecentArchives, paths);
}

QStringList Settings::recentFolders() const
{
    return m_settings->value(kRecentFolders).toStringList();
}

void Settings::setRecentFolders(const QStringList &paths)
{
    m_settings->setValue(kRecentFolders, paths);
}

bool Settings::saveHistory() const
{
    return m_settings->value(kSaveHistory, true).toBool();
}

void Settings::setSaveHistory(bool save)
{
    m_settings->setValue(kSaveHistory, save);
}

namespace {

const QString kCreateType = QStringLiteral("create/type");
const QString kCreateLevel = QStringLiteral("create/level");
const QString kCreateMethod = QStringLiteral("create/method");

// Stored by name, so the file stays readable and survives reordering.
constexpr std::array<std::pair<ArchiveType, std::string_view>, 11> kTypeNames{{
    {ArchiveType::SevenZip, "7z"},
    {ArchiveType::Zip, "zip"},
    {ArchiveType::Tar, "tar"},
    {ArchiveType::Gzip, "gzip"},
    {ArchiveType::Bzip2, "bzip2"},
    {ArchiveType::Xz, "xz"},
    {ArchiveType::Wim, "wim"},
    {ArchiveType::Zstd, "zstd"},
    {ArchiveType::Brotli, "brotli"},
    {ArchiveType::Zpaq, "zpaq"},
    {ArchiveType::Upx, "upx"},
}};
constexpr std::array<std::pair<CompressionLevel, std::string_view>, 6> kLevelNames{{
    {CompressionLevel::Store, "store"},
    {CompressionLevel::Fastest, "fastest"},
    {CompressionLevel::Fast, "fast"},
    {CompressionLevel::Normal, "normal"},
    {CompressionLevel::Maximum, "maximum"},
    {CompressionLevel::Ultra, "ultra"},
}};

template <typename Enum, std::size_t N>
Enum fromName(const std::array<std::pair<Enum, std::string_view>, N> &names, const QString &name,
              Enum fallback)
{
    for (const auto &[value, text] : names) {
        if (name == QLatin1StringView(text.data(), qsizetype(text.size())))
            return value;
    }
    return fallback;
}

template <typename Enum, std::size_t N>
QString toName(const std::array<std::pair<Enum, std::string_view>, N> &names, Enum value)
{
    for (const auto &[candidate, text] : names) {
        if (candidate == value)
            return QString::fromLatin1(text.data(), qsizetype(text.size()));
    }
    return QString();
}

} // namespace

ArchiveType Settings::createType() const
{
    return fromName(kTypeNames, m_settings->value(kCreateType).toString(), ArchiveType::SevenZip);
}

void Settings::setCreateType(ArchiveType type)
{
    m_settings->setValue(kCreateType, toName(kTypeNames, type));
}

CompressionLevel Settings::createLevel() const
{
    return fromName(kLevelNames, m_settings->value(kCreateLevel).toString(), CompressionLevel::Normal);
}

void Settings::setCreateLevel(CompressionLevel level)
{
    m_settings->setValue(kCreateLevel, toName(kLevelNames, level));
}

QString Settings::createMethod() const
{
    return m_settings->value(kCreateMethod).toString();
}

void Settings::setCreateMethod(const QString &method)
{
    m_settings->setValue(kCreateMethod, method);
}

Filters Settings::filters() const
{
    Filters filters;
    m_settings->beginGroup(QStringLiteral("filters"));
    filters.enabled = m_settings->value(QStringLiteral("enabled"), false).toBool();
    filters.includeOnly = m_settings->value(QStringLiteral("includeOnly")).toStringList();
    filters.includeRecursive = m_settings->value(QStringLiteral("includeRecursive"), true).toBool();
    filters.exclude = m_settings->value(QStringLiteral("exclude")).toStringList();
    filters.excludeRecursive = m_settings->value(QStringLiteral("excludeRecursive"), true).toBool();
    m_settings->endGroup();
    return filters;
}

void Settings::setFilters(const Filters &filters)
{
    m_settings->beginGroup(QStringLiteral("filters"));
    m_settings->setValue(QStringLiteral("enabled"), filters.enabled);
    m_settings->setValue(QStringLiteral("includeOnly"), filters.includeOnly);
    m_settings->setValue(QStringLiteral("includeRecursive"), filters.includeRecursive);
    m_settings->setValue(QStringLiteral("exclude"), filters.exclude);
    m_settings->setValue(QStringLiteral("excludeRecursive"), filters.excludeRecursive);
    m_settings->endGroup();
}

QList<CreatePreset> Settings::createPresets() const
{
    QList<CreatePreset> presets;
    const int size = m_settings->beginReadArray(QStringLiteral("createPresets"));
    for (int i = 0; i < size; ++i) {
        m_settings->setArrayIndex(i);
        CreatePreset preset;
        preset.name = m_settings->value(QStringLiteral("name")).toString();
        SevenZipAddOptions &o = preset.options;
        o.type = fromName(kTypeNames, m_settings->value(QStringLiteral("type")).toString(),
                          ArchiveType::SevenZip);
        o.level = fromName(kLevelNames, m_settings->value(QStringLiteral("level")).toString(),
                           CompressionLevel::Normal);
        o.method = m_settings->value(QStringLiteral("method")).toString();
        o.solid = m_settings->value(QStringLiteral("solid"), true).toBool();
        o.encryptNames = m_settings->value(QStringLiteral("encryptNames")).toBool();
        o.zipAes = m_settings->value(QStringLiteral("zipAes"), false).toBool();
        o.volumeSize = qMax<qint64>(0, m_settings->value(QStringLiteral("volumeSize")).toLongLong());
        o.tarBefore = m_settings->value(QStringLiteral("tarBefore"), false).toBool();
        o.longWindow = m_settings->value(QStringLiteral("longWindow"), false).toBool();
        if (!preset.name.isEmpty())
            presets << preset;
    }
    m_settings->endArray();
    return presets;
}

void Settings::setCreatePresets(const QList<CreatePreset> &presets)
{
    m_settings->remove(QStringLiteral("createPresets"));
    m_settings->beginWriteArray(QStringLiteral("createPresets"), int(presets.size()));
    for (int i = 0; i < presets.size(); ++i) {
        const SevenZipAddOptions &o = presets.at(i).options;
        m_settings->setArrayIndex(i);
        m_settings->setValue(QStringLiteral("name"), presets.at(i).name);
        m_settings->setValue(QStringLiteral("type"), toName(kTypeNames, o.type));
        m_settings->setValue(QStringLiteral("level"), toName(kLevelNames, o.level));
        m_settings->setValue(QStringLiteral("method"), o.method);
        m_settings->setValue(QStringLiteral("solid"), o.solid);
        m_settings->setValue(QStringLiteral("encryptNames"), o.encryptNames);
        m_settings->setValue(QStringLiteral("zipAes"), o.zipAes);
        m_settings->setValue(QStringLiteral("volumeSize"), o.volumeSize);
        m_settings->setValue(QStringLiteral("tarBefore"), o.tarBefore);
        m_settings->setValue(QStringLiteral("longWindow"), o.longWindow);
    }
    m_settings->endArray();
}


bool Settings::peazipImported() const
{
    return m_settings->contains(kImportSource);
}

int Settings::importPeaZipConf(const PeaZipConfData &data, const QString &sourcePath)
{
    const int imported = importVersion();
    int taken = 0;
    for (const ImportedSetting &setting : kImportedSettings) {
        if (setting.version <= imported || m_settings->contains(setting.key))
            continue;
        if (const std::optional<QVariant> value = setting.value(data)) {
            m_settings->setValue(setting.key, *value);
            ++taken;
        }
    }
    m_settings->setValue(kImportVersionKey, kImportVersion);
    m_settings->setValue(kImportSource, sourcePath);
    m_settings->setValue(kImportDate, QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    return taken;
}

void Settings::sync()
{
    m_settings->sync();
}

QString Settings::fileName() const
{
    return m_settings->fileName();
}

} // namespace ceazip::core
