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

bool Settings::peazipImported() const
{
    return m_settings->contains(kImportSource);
}

void Settings::importPeaZipConf(const PeaZipConfData &data, const QString &sourcePath)
{
    const QString language = data.value(QStringLiteral("lang_file"));
    if (isLanguageFileName(language))
        setLanguageFile(language);
    if (const auto policy = policyFromNumber(data.value(QStringLiteral("extopt7z"))))
        setOverwritePolicy(*policy);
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
