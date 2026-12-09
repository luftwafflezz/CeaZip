// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: application entry point
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "MainWindow.h"

#include "core/AppInfo.h"

#include <QApplication>
#include <QCommandLineParser>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(ceazip::core::applicationName());
    QApplication::setOrganizationName(ceazip::core::organizationName());
    QApplication::setApplicationVersion(ceazip::core::versionString());

    QCommandLineParser parser;
    parser.setApplicationDescription(ceazip::core::peazipCredit());
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    ceazip::app::MainWindow window;
    window.show();
    return QApplication::exec();
}
