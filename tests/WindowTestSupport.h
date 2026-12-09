// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: helpers shared by the window tests
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QWidget>

#include <functional>

namespace testsupport {

inline void writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size())
        qFatal("cannot write %s", qPrintable(path));
}

inline QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Calls handler on the first visible top-level widget of type T, from the
// event loop the test is waiting in. Static dialogs (QMessageBox::warning,
// QInputDialog::getText) block in their own loop, so they are answered this
// way. The watch belongs to owner: deleting owner drops handlers that have
// not run, so they cannot outlive the test that set them.
template <typename T>
void whenShown(QObject *owner, std::function<void(T *)> handler)
{
    auto *timer = new QTimer(owner);
    timer->setInterval(20);
    QObject::connect(timer, &QTimer::timeout, timer, [timer, handler]() {
        const QWidgetList widgets = QApplication::topLevelWidgets();
        for (QWidget *widget : widgets) {
            auto *match = qobject_cast<T *>(widget);
            if (match && match->isVisible()) {
                timer->stop();
                timer->deleteLater();
                handler(match);
                return;
            }
        }
    });
    timer->start();
}

// Closes every visible top-level widget but keep.
inline void closeOtherWindows(const QWidget *keep)
{
    const QWidgetList widgets = QApplication::topLevelWidgets();
    for (QWidget *widget : widgets) {
        if (widget != keep && widget->isVisible())
            widget->close();
    }
}

} // namespace testsupport
