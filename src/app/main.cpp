// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: application entry point
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "MainWindow.h"
#include "PeaZipTranslator.h"
#include "Startup.h"

#include "core/AppInfo.h"
#include "core/LanguageFile.h"
#include "core/PeaZipConf.h"
#include "core/Settings.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QStatusBar>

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

    ceazip::core::Settings settings;
    const bool imported =
        ceazip::app::importPeaZipSettingsOnce(settings, ceazip::core::findPeaZipConf());

    // Installed before any window exists, so every tr() text is translated.
    const std::unique_ptr<ceazip::app::PeaZipTranslator> translator =
        ceazip::app::translatorFor(settings.languageFile(), ceazip::core::languageFolders());
    if (translator)
        QCoreApplication::installTranslator(translator.get());

    ceazip::app::MainWindow window(settings);
    if (imported) {
        window.statusBar()->showMessage(
            QCoreApplication::translate("main", "Settings imported from PeaZip."));
    }
    window.show();
    return QApplication::exec();
}
