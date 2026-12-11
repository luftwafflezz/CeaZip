// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: application name, version and credits
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QString>
#include <QVersionNumber>

namespace ceazip::core {

// Application name as shown to users and used for settings paths.
QString applicationName();

// The freedesktop application id: the name of the .desktop file, the
// icon and the metainfo.
QString applicationId();

// Organization name used by QSettings and QStandardPaths.
QString organizationName();

// CeaZip's own version, from the CMake project version.
QVersionNumber version();
QString versionString();

QString homepageUrl();

// Short credit line for PeaZip, shown in the About box and --version output.
QString peazipCredit();

} // namespace ceazip::core
