// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: main window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "MainWindow.h"

#include "core/AppInfo.h"

#include <QAction>
#include <QApplication>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>

namespace ceazip::app {

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(core::applicationName());
    resize(960, 600);

    auto *placeholder = new QLabel(tr("CeaZip is under construction."), this);
    placeholder->setAlignment(Qt::AlignCenter);
    setCentralWidget(placeholder);

    createMenus();
    statusBar()->showMessage(tr("Ready"));
}

void MainWindow::createMenus()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    QAction *quitAction = fileMenu->addAction(tr("&Quit"), qApp, &QApplication::quit);
    quitAction->setShortcut(QKeySequence::Quit);
    quitAction->setMenuRole(QAction::QuitRole);

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction *aboutAction = helpMenu->addAction(tr("&About CeaZip"), this, &MainWindow::showAbout);
    aboutAction->setMenuRole(QAction::AboutRole);
    QAction *aboutQtAction = helpMenu->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
    aboutQtAction->setMenuRole(QAction::AboutQtRole);
}

void MainWindow::showAbout()
{
    const QString text =
        tr("<h3>CeaZip %1</h3>"
           "<p>A cross-platform archive manager written in C++ with Qt.</p>"
           "<p>%2</p>"
           "<p>CeaZip is free software: you can redistribute it and/or modify it under "
           "the terms of the GNU Lesser General Public License, version 3 or (at your "
           "option) any later version. It comes with ABSOLUTELY NO WARRANTY.</p>"
           "<p><a href=\"%3\">%3</a></p>")
            .arg(core::versionString(), core::peazipCredit().toHtmlEscaped(), core::homepageUrl());
    QMessageBox::about(this, tr("About CeaZip"), text);
}

} // namespace ceazip::app
