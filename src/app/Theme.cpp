// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: light and dark themes
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (the colour settings)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "app/Theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTimer>

#include <optional>

namespace ceazip::app {

namespace {

// What the application had before a theme was applied.
struct Original
{
    QString style;
    QPalette palette;
};

std::optional<Original> &original()
{
    static std::optional<Original> saved;
    return saved;
}

// The theme applied, and its palette.
std::optional<core::Theme> &applied()
{
    static std::optional<core::Theme> theme;
    return theme;
}

QPalette paletteFor(core::Theme theme);

// Some desktops set their own palette again later (Plasma, when its colour
// scheme changes): the chosen theme's is put back.
class PaletteGuard : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange && applied()
            && !m_pending) {
            m_pending = true;
            QTimer::singleShot(0, this, [this]() {
                m_pending = false;
                if (applied()) {
                    const QPalette ours = paletteFor(*applied());
                    if (QApplication::palette() != ours)
                        QApplication::setPalette(ours);
                }
            });
        }
        return QObject::eventFilter(watched, event);
    }

private:
    bool m_pending = false;
};

void guardPalette()
{
    static PaletteGuard *guard = nullptr;
    if (!guard) {
        guard = new PaletteGuard(qApp);
        qApp->installEventFilter(guard);
    }
}

QPalette darkPalette()
{
    // Every role set: nothing comes over from the palette before.
    QPalette p(Qt::black);
    const QColor window(45, 45, 48);
    const QColor base(30, 30, 32);
    const QColor text(230, 230, 230);
    const QColor disabled(130, 130, 130);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, QColor(40, 40, 43));
    p.setColor(QPalette::ToolTipBase, window);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, disabled);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, window);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor(255, 90, 90));
    p.setColor(QPalette::Light, QColor(70, 70, 74));
    p.setColor(QPalette::Midlight, QColor(58, 58, 62));
    p.setColor(QPalette::Mid, QColor(38, 38, 40));
    p.setColor(QPalette::Dark, QColor(20, 20, 22));
    p.setColor(QPalette::Shadow, Qt::black);
    // White on it: 5:1.
    p.setColor(QPalette::Highlight, QColor(38, 110, 190));
    p.setColor(QPalette::HighlightedText, Qt::white);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    p.setColor(QPalette::Accent, QColor(38, 110, 190));
#endif
    p.setColor(QPalette::Link, QColor(100, 170, 255));
    p.setColor(QPalette::LinkVisited, QColor(170, 130, 255));
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, disabled);
    p.setColor(QPalette::Disabled, QPalette::Highlight, QColor(80, 80, 80));
    return p;
}

QPalette lightPalette()
{
    QPalette p(Qt::black);
    const QColor window(239, 239, 239);
    const QColor text(20, 20, 20);
    const QColor disabled(150, 150, 150);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, Qt::white);
    p.setColor(QPalette::AlternateBase, QColor(247, 247, 247));
    p.setColor(QPalette::ToolTipBase, QColor(255, 255, 220));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, disabled);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, window);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::Light, Qt::white);
    p.setColor(QPalette::Midlight, QColor(227, 227, 227));
    p.setColor(QPalette::Mid, QColor(160, 160, 160));
    p.setColor(QPalette::Dark, QColor(120, 120, 120));
    p.setColor(QPalette::Shadow, QColor(60, 60, 60));
    p.setColor(QPalette::Highlight, QColor(30, 110, 170));
    p.setColor(QPalette::HighlightedText, Qt::white);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    p.setColor(QPalette::Accent, QColor(30, 110, 170));
#endif
    p.setColor(QPalette::Link, QColor(0, 90, 200));
    p.setColor(QPalette::LinkVisited, QColor(110, 50, 170));
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, disabled);
    return p;
}

QPalette paletteFor(core::Theme theme)
{
    return theme == core::Theme::Dark ? darkPalette() : lightPalette();
}

} // namespace

void applyTheme(core::Theme theme)
{
    if (theme == core::Theme::System) {
        // Back to what the application had when a theme was first applied;
        // nothing to undo when none was.
        applied().reset();
        if (original()) {
            if (QApplication::style()->name() != original()->style)
                QApplication::setStyle(QStyleFactory::create(original()->style));
            QApplication::setPalette(original()->palette);
            original().reset();
        }
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        QGuiApplication::styleHints()->unsetColorScheme();
#endif
        return;
    }
    if (!original())
        original() = Original{QApplication::style()->name(), QApplication::palette()};
    // Fusion draws with the palette alone, whatever the desktop's style.
    if (QApplication::style()->name().compare(QStringLiteral("fusion"), Qt::CaseInsensitive) != 0)
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QGuiApplication::styleHints()->setColorScheme(theme == core::Theme::Dark ? Qt::ColorScheme::Dark
                                                                              : Qt::ColorScheme::Light);
#endif
    applied() = theme;
    guardPalette();
    QApplication::setPalette(paletteFor(theme));
}

} // namespace ceazip::app
