// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the window's theme and layout
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/MainWindow.h"
#include "app/SettingsDialog.h"
#include "app/Theme.h"
#include "core/Settings.h"
#include "core/backends/SevenZipCommand.h"

#include "WindowTestSupport.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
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
        m_watchers = std::make_unique<QObject>();
        m_settingsDir = std::make_unique<QTemporaryDir>();
        m_settings = std::make_unique<core::Settings>(m_settingsDir->filePath(QStringLiteral("CeaZip.conf")));
    }

    void cleanup()
    {
        m_watchers.reset();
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

    // Options > Settings: everything at once, applied as the menus do.
    void settingsDialog()
    {
        app::MainWindow window(*m_settings);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        // Ctrl+, on every desktop (Qt's Preferences key is unbound on most
        // Linux ones).
        QVERIFY(window.findChild<QAction *>(QStringLiteral("settings"))->shortcuts().contains(
            QKeySequence(Qt::CTRL | Qt::Key_Comma)));
        // Opens with the window's state.
        window.findChild<QAction *>(QStringLiteral("themeLight"))->trigger();
        bool shown = false;
        testsupport::whenShown<app::SettingsDialog>(m_watchers.get(), [&shown](app::SettingsDialog *dialog) {
            shown = true;
            QCOMPARE(dialog->choice().theme, core::Theme::Light);
            dialog->findChild<QCheckBox *>(QStringLiteral("browsePackages"))->setChecked(false);
            dialog->findChild<QCheckBox *>(QStringLiteral("sidePanel"))->setChecked(false);
            dialog->findChild<QCheckBox *>(QStringLiteral("navigationBar"))->setChecked(false);
            dialog->findChild<QCheckBox *>(QStringLiteral("statusBar"))->setChecked(false);
            auto *theme = dialog->findChild<QComboBox *>(QStringLiteral("theme"));
            theme->setCurrentIndex(theme->findData(int(core::Theme::Dark)));
            auto *overwrite = dialog->findChild<QComboBox *>(QStringLiteral("overwrite"));
            overwrite->setCurrentIndex(overwrite->findData(int(core::OverwritePolicy::Overwrite)));
            auto *view = dialog->findChild<QComboBox *>(QStringLiteral("archiveView"));
            view->setCurrentIndex(view->findData(int(core::ArchiveView::Flat)));
            dialog->findChild<QCheckBox *>(QStringLiteral("toolBar"))->setChecked(false);
            dialog->findChild<QCheckBox *>(QStringLiteral("saveHistory"))->setChecked(false);
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("settings"))->trigger();
        QTRY_VERIFY(shown);
        QCOMPARE(m_settings->theme(), core::Theme::Dark);
        QVERIFY(window.findChild<QAction *>(QStringLiteral("themeDark"))->isChecked());
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() < 100);
        QCOMPARE(m_settings->overwritePolicy(), core::OverwritePolicy::Overwrite);
        QCOMPARE(m_settings->archiveView(), core::ArchiveView::Flat);
        QVERIFY(!m_settings->layout().toolBar);
        QVERIFY(!window.findChild<QToolBar *>(QStringLiteral("archiveToolBar"))->isVisible());
        QVERIFY(!window.findChild<QAction *>(QStringLiteral("showToolBar"))->isChecked());
        QVERIFY(!m_settings->saveHistory());
        QVERIFY(!m_settings->browsePackages());
        const core::Layout layout = m_settings->layout();
        QVERIFY(!layout.sidePanel && !layout.navigationBar && !layout.statusBar);
        QVERIFY(!window.findChild<QWidget *>(QStringLiteral("sidePanel"))->isVisible());
    }

    // OK with nothing changed changes nothing and asks nothing, even with
    // a saved language whose file is gone.
    void settingsUnchanged()
    {
        m_settings->setLanguageFile(QStringLiteral("gone.txt"));
        app::MainWindow window(*m_settings);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        bool asked = false;
        testsupport::whenShown<QMessageBox>(m_watchers.get(), [&asked](QMessageBox *box) {
            asked = true;
            box->button(QMessageBox::No)->click();
        });
        bool shown = false;
        testsupport::whenShown<app::SettingsDialog>(m_watchers.get(), [&shown](app::SettingsDialog *dialog) {
            shown = true;
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("settings"))->trigger();
        QTRY_VERIFY(shown);
        QTest::qWait(100);
        QVERIFY(!asked);
        QCOMPARE(m_settings->languageFile(), QStringLiteral("gone.txt"));
    }

    // The archive view shown is the saved one, which the window's can
    // differ from (a bookmark opened in the other view).
    void settingsArchiveViewIsTheSavedOne()
    {
        m_settings->setArchiveView(core::ArchiveView::Browse);
        app::MainWindow window(*m_settings);
        QAction *flat = window.findChild<QAction *>(QStringLiteral("flatView"));
        QVERIFY(flat);
        flat->blockSignals(true);
        flat->setChecked(true);
        flat->blockSignals(false);
        core::ArchiveView shownView = core::ArchiveView::Flat;
        testsupport::whenShown<app::SettingsDialog>(m_watchers.get(), [&shownView](app::SettingsDialog *dialog) {
            shownView = dialog->choice().archiveView;
            auto *view = dialog->findChild<QComboBox *>(QStringLiteral("archiveView"));
            view->setCurrentIndex(view->findData(int(core::ArchiveView::Flat)));
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("settings"))->trigger();
        QTRY_COMPARE(shownView, core::ArchiveView::Browse);
        // Chosen, it is saved, though the window already shows it.
        QTRY_COMPARE(m_settings->archiveView(), core::ArchiveView::Flat);
    }

    // A language chosen there: as from the Language menu, saved and asking
    // to restart.
    void settingsLanguage()
    {
        const QString share = m_home.filePath(QStringLiteral("share"));
        QVERIFY(QDir().mkpath(share + QStringLiteral("/CeaZip/lang")));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_LANG_DIR "/it.txt"), share + QStringLiteral("/CeaZip/lang/it.txt")));
        qputenv("XDG_DATA_HOME", QFile::encodeName(share));
        app::MainWindow window(*m_settings);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        bool restart = false;
        connect(&window, &app::MainWindow::restartRequested, this, [&restart]() { restart = true; });
        bool asked = false;
        testsupport::whenShown<app::SettingsDialog>(m_watchers.get(), [this, &asked](app::SettingsDialog *dialog) {
            auto *language = dialog->findChild<QComboBox *>(QStringLiteral("language"));
            language->setCurrentIndex(language->findData(QStringLiteral("it.txt")));
            QVERIFY(language->currentIndex() > 0);
            testsupport::whenShown<QMessageBox>(m_watchers.get(), [&asked](QMessageBox *box) {
                asked = true;
                box->button(QMessageBox::No)->click();
            });
            dialog->accept();
        });
        window.findChild<QAction *>(QStringLiteral("settings"))->trigger();
        QTRY_VERIFY(asked);
        QCOMPARE(m_settings->languageFile(), QStringLiteral("it.txt"));
        QVERIFY(!restart);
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
    std::unique_ptr<QObject> m_watchers;
};

QTEST_MAIN(TestAppearance)
#include "tst_appearance.moc"
