// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the application icon
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/AppIcon.h"

#include "core/AppInfo.h"

namespace ceazip::app {

QIcon applicationIcon()
{
    // Built in, for a CeaZip run from its build folder.
    QIcon builtIn;
    for (int size : {16, 32, 48, 64, 128, 256})
        builtIn.addFile(QStringLiteral(":/icons/%1.png").arg(size), QSize(size, size));
    return QIcon::fromTheme(core::applicationId(), builtIn);
}

} // namespace ceazip::app
