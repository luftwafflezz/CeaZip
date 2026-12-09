// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: CeaZip's settings
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Settings.h"

#include "core/AppInfo.h"
#include "core/PeaZipConf.h"

#include <QDateTime>
#include <QSettings>

#include <optional>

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

int Settings::importVersion() const
{
    if (m_settings->contains(kImportVersionKey))
        return m_settings->value(kImportVersionKey).toInt();
    // Imports from before versions were recorded.
    return m_settings->contains(kImportSource) ? 1 : 0;
}

bool Settings::peazipImported() const
{
    return m_settings->contains(kImportSource);
}

void Settings::importPeaZipConf(const PeaZipConfData &data, const QString &sourcePath)
{
    const int imported = importVersion();
    for (const ImportedSetting &setting : kImportedSettings) {
        if (setting.version <= imported || m_settings->contains(setting.key))
            continue;
        if (const std::optional<QVariant> value = setting.value(data))
            m_settings->setValue(setting.key, *value);
    }
    m_settings->setValue(kImportVersionKey, kImportVersion);
    m_settings->setValue(kImportSource, sourcePath);
    m_settings->setValue(kImportDate, QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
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
