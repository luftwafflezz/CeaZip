// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: application name, version and credits
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/AppInfo.h"

#include "core/BuildInfo.h"

namespace ceazip::core {

QString applicationName()
{
    return QStringLiteral("CeaZip");
}

QString applicationId()
{
    return QStringLiteral("io.github.luftwafflezz.CeaZip");
}

QString organizationName()
{
    return QStringLiteral("CeaZip");
}

QVersionNumber version()
{
    return QVersionNumber(CEAZIP_VERSION_MAJOR, CEAZIP_VERSION_MINOR, CEAZIP_VERSION_PATCH);
}

QString versionString()
{
    return QStringLiteral(CEAZIP_VERSION_STRING);
}

QString homepageUrl()
{
    return QStringLiteral(CEAZIP_HOMEPAGE_URL);
}

QString peazipCredit()
{
    return QStringLiteral("Based on PeaZip, Copyright (C) 2006-2026 Giorgio Tani, "
                          "licensed under the GNU LGPL v3 or later.");
}

} // namespace ceazip::core
