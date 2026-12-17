// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: application entry point
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "AppIcon.h"
#include "MainWindow.h"
#include "PeaZipTranslator.h"
#include "Startup.h"
#include "TextSafety.h"

#include "core/AppInfo.h"
#include "core/LanguageFile.h"
#include "core/PeaZipConf.h"
#include "core/Settings.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QStatusBar>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(ceazip::core::applicationName());
    QApplication::setOrganizationName(ceazip::core::organizationName());
    QApplication::setApplicationVersion(ceazip::core::versionString());
    // Wayland compositors find the icon and the entry by this name.
    QGuiApplication::setDesktopFileName(ceazip::core::applicationId());
    QApplication::setWindowIcon(ceazip::app::applicationIcon());
    ceazip::app::protectRichText();

    QCommandLineParser parser;
    parser.setApplicationDescription(ceazip::core::peazipCredit());
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("path"),
                                 QCoreApplication::translate("main", "Folder or archive to open."),
                                 QStringLiteral("[path]"));
    parser.process(app);

    ceazip::core::Settings settings;
    const bool imported =
        ceazip::app::importPeaZipSettings(settings, ceazip::core::findPeaZipConf());

    ceazip::app::ensureDefaultBookmarks(
        settings, QDir::homePath(),
        {QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),
         QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
         QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
         QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
         QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
         QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)});

    // Installed before any window exists, so every tr() text is translated.
    const std::unique_ptr<ceazip::app::PeaZipTranslator> translator =
        ceazip::app::translatorFor(settings.languageFile(), ceazip::core::languageFolders());
    if (translator)
        QCoreApplication::installTranslator(translator.get());

    ceazip::app::MainWindow window(settings);
    QString startMessage;
    window.showTarget(
        ceazip::app::startTarget(parser.positionalArguments(), settings, &startMessage));
    if (!startMessage.isEmpty()) {
        window.statusBar()->showMessage(startMessage);
    } else if (imported) {
        window.statusBar()->showMessage(
            QCoreApplication::translate("main", "Settings imported from PeaZip."));
    }
    QObject::connect(&window, &ceazip::app::MainWindow::restartRequested, &window,
                     [&window, &settings](const QStringList &arguments) {
                         // Saved before the new CeaZip reads it.
                         settings.setWindowGeometry(window.saveGeometry());
                         settings.sync();
                         // "--": a place whose name starts with "-" is no option.
                         QStringList all{QStringLiteral("--")};
                         all << arguments;
                         if (QProcess::startDetached(QCoreApplication::applicationFilePath(), all))
                             window.close();
                         else
                             window.statusBar()->showMessage(QCoreApplication::translate(
                                 "main", "CeaZip could not be started again: restart it to change the language."));
                     });
    window.show();
    return QApplication::exec();
}
