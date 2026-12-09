// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: main window
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QMainWindow>

namespace ceazip::app {

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    void createMenus();
    void showAbout();
};

} // namespace ceazip::app
