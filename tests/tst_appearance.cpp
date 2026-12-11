// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the window's theme and layout
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/MainWindow.h"
#include "app/Theme.h"
#include "core/Settings.h"
#include "core/backends/SevenZipCommand.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPalette>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>

using namespace ceazip;

class TestAppearance : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("HOME", QFile::encodeName(m_home.path()));
    }

    void init()
    {
        m_settingsDir = std::make_unique<QTemporaryDir>();
        m_settings = std::make_unique<core::Settings>(m_settingsDir->filePath(QStringLiteral("CeaZip.conf")));
    }

    void cleanup()
    {
        m_settings.reset();
        app::applyTheme(core::Theme::System);
    }

    // View menu: each bar hidden and shown, and so in the next window.
    void barsAreKept()
    {
        {
            app::MainWindow window(*m_settings);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            QToolBar *toolBar = window.findChild<QToolBar *>(QStringLiteral("archiveToolBar"));
            QWidget *side = window.findChild<QWidget *>(QStringLiteral("sidePanel"));
            QWidget *navigation = window.findChild<QWidget *>(QStringLiteral("navigationBar"));
            QVERIFY(toolBar && side && navigation);
            QVERIFY(toolBar->isVisible() && side->isVisible() && navigation->isVisible());
            QVERIFY(window.statusBar()->isVisible());
            for (const char *name : {"showToolBar", "showSidePanel", "showNavigationBar", "showStatusBar"}) {
                QAction *a = window.findChild<QAction *>(QLatin1String(name));
                QVERIFY2(a && a->isCheckable() && a->isChecked(), name);
            }
            window.findChild<QAction *>(QStringLiteral("showToolBar"))->trigger();
            window.findChild<QAction *>(QStringLiteral("showSidePanel"))->trigger();
            window.findChild<QAction *>(QStringLiteral("showStatusBar"))->trigger();
            QVERIFY(!toolBar->isVisible());
            QVERIFY(!side->isVisible());
            QVERIFY(navigation->isVisible());
            QVERIFY(!window.statusBar()->isVisible());
            QVERIFY(!m_settings->layout().toolBar);
            QVERIFY(!m_settings->layout().sidePanel);
        }
        app::MainWindow window(*m_settings);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(!window.findChild<QToolBar *>(QStringLiteral("archiveToolBar"))->isVisible());
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("sidePanel"))->isVisible());
        QVERIFY(!window.findChild<QAction *>(QStringLiteral("showSidePanel"))->isChecked());
        QVERIFY(!window.statusBar()->isVisible());
        QVERIFY(window.findChild<QWidget *>(QStringLiteral("navigationBar"))->isVisible());
        // And the address bar, hidden and back.
        window.findChild<QAction *>(QStringLiteral("showNavigationBar"))->trigger();
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("navigationBar"))->isVisible());
        QVERIFY(!m_settings->layout().navigationBar);
    }

    // A hidden status bar still shows what must not go unseen: an error,
    // and that filters are on.
    void hiddenStatusBarStillWarns()
    {
        core::Layout layout;
        layout.statusBar = false;
        m_settings->setLayout(layout);
        app::MainWindow window(*m_settings);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(!window.statusBar()->isVisible());
        auto *address = window.findChild<QLineEdit *>(QStringLiteral("addressBar"));
        address->setText(m_home.filePath(QStringLiteral("missing")));
        emit address->returnPressed();
        QTRY_VERIFY(window.statusBar()->isVisible());
        QVERIFY(!window.statusBar()->currentMessage().isEmpty());
        // Gone with the message.
        window.statusBar()->showMessage(QStringLiteral("something else"));
        QTRY_VERIFY(!window.statusBar()->isVisible());

        core::Filters filters;
        filters.enabled = true;
        filters.exclude = {QStringLiteral("*.tmp")};
        m_settings->setFilters(filters);
        app::MainWindow filtered(*m_settings);
        filtered.show();
        QVERIFY(QTest::qWaitForWindowExposed(&filtered));
        QVERIFY(filtered.statusBar()->isVisible());
    }

    // Ctrl+L with the address bar hidden shows it.
    void addressKeyShowsTheBar()
    {
        core::Layout layout;
        layout.navigationBar = false;
        m_settings->setLayout(layout);
        app::MainWindow window(*m_settings);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTest::keyClick(&window, Qt::Key_L, Qt::ControlModifier);
        QVERIFY(window.findChild<QWidget *>(QStringLiteral("navigationBar"))->isVisible());
        QVERIFY(window.findChild<QWidget *>(QStringLiteral("addressBar"))->hasFocus());
        QVERIFY(m_settings->layout().navigationBar);
    }

    // A desktop that sets its own palette later (Plasma, on a colour
    // scheme change) does not undo the chosen theme.
    void themeSurvivesThePlatform()
    {
        app::applyTheme(core::Theme::Dark);
        QPalette desktop;
        desktop.setColor(QPalette::Window, QColor(250, 250, 250));
        QApplication::setPalette(desktop);
        QTRY_VERIFY(qApp->palette().color(QPalette::Window).lightness() < 100);
        // Once put back, it stays: no palette changes after.
        struct Counter : QObject
        {
            int changes = 0;
            bool eventFilter(QObject *, QEvent *event) override
            {
                if (event->type() == QEvent::ApplicationPaletteChange)
                    ++changes;
                return false;
            }
        } counter;
        QTest::qWait(50);
        qApp->installEventFilter(&counter);
        QTest::qWait(200);
        qApp->removeEventFilter(&counter);
        QCOMPARE(counter.changes, 0);
        app::applyTheme(core::Theme::System);
        // Back to System, the desktop's own palette goes through.
        QApplication::setPalette(desktop);
        QCoreApplication::processEvents();
        QCOMPARE(qApp->palette().color(QPalette::Window), QColor(250, 250, 250));
    }

    // Options > Theme: dark or light whatever the desktop's, and kept.
    void themes()
    {
        {
            app::MainWindow window(*m_settings);
            QAction *dark = window.findChild<QAction *>(QStringLiteral("themeDark"));
            QAction *light = window.findChild<QAction *>(QStringLiteral("themeLight"));
            QAction *system = window.findChild<QAction *>(QStringLiteral("themeSystem"));
            QVERIFY(dark && light && system);
            QVERIFY(system->isChecked());
            dark->trigger();
            QVERIFY(qApp->palette().color(QPalette::Window).lightness() < 100);
            QVERIFY(qApp->palette().color(QPalette::WindowText).lightness() > 155);
            QCOMPARE(m_settings->theme(), core::Theme::Dark);
            QCOMPARE(qApp->style()->name(), QStringLiteral("fusion"));
            light->trigger();
            QVERIFY(qApp->palette().color(QPalette::Window).lightness() > 155);
            QCOMPARE(m_settings->theme(), core::Theme::Light);
            dark->trigger();
        }
        app::applyTheme(core::Theme::System);
        app::MainWindow window(*m_settings);
        QVERIFY(window.findChild<QAction *>(QStringLiteral("themeDark"))->isChecked());
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() < 100);
    }

    // System: what the application had before any theme.
    void systemRestores()
    {
        // A desktop whose style is not Fusion.
        QVERIFY(QStyleFactory::keys().contains(QStringLiteral("Windows")));
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Windows")));
        const QPalette before = qApp->palette();
        const QString style = qApp->style()->name();
        app::applyTheme(core::Theme::Dark);
        app::applyTheme(core::Theme::System);
        QCOMPARE(qApp->style()->name(), style);
        QCOMPARE(qApp->palette().color(QPalette::Window), before.color(QPalette::Window));
    }

    // The window's size comes back.
    void geometryIsKept()
    {
        {
            app::MainWindow window(*m_settings);
            window.resize(700, 456);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            window.close();
        }
        QVERIFY(!m_settings->windowGeometry().isEmpty());
        app::MainWindow window(*m_settings);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.size(), QSize(700, 456));
    }

private:
    QTemporaryDir m_home;
    std::unique_ptr<QTemporaryDir> m_settingsDir;
    std::unique_ptr<core::Settings> m_settings;
};

QTEST_MAIN(TestAppearance)
#include "tst_appearance.moc"
