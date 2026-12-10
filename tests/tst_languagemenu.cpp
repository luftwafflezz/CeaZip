// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the main window's Language menu
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/MainWindow.h"

#include "app/PeaZipTranslator.h"
#include "app/Startup.h"
#include "core/Settings.h"

#include "WindowTestSupport.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip;

namespace {

QAction *actionNamed(QMenu *menu, const QString &text)
{
    const QList<QAction *> actions = menu->actions();
    for (QAction *action : actions) {
        if (action->text() == text)
            return action;
    }
    return nullptr;
}

} // namespace

class TestLanguageMenu : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_data.isValid());
        // CeaZip's own language folder: ~/.local/share/CeaZip/lang.
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_data.path()));
        const QString folder = m_data.filePath(QStringLiteral("CeaZip/lang"));
        QVERIFY(QDir().mkpath(folder));
        const QString fixture = QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/first/xx.txt");
        QVERIFY(QFile::copy(fixture, folder + QStringLiteral("/xx.txt")));
        // A default.txt is PeaZip's English, which CeaZip has built in.
        QVERIFY(QFile::copy(fixture, folder + QStringLiteral("/default.txt")));
    }

    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_settings = std::make_unique<core::Settings>(m_dir->filePath(QStringLiteral("CeaZip.conf")));
    }

    void cleanup()
    {
        m_settings.reset();
        m_dir.reset();
    }

    void listsLanguages()
    {
        app::MainWindow window(*m_settings);
        auto *menu = window.findChild<QMenu *>(QStringLiteral("languageMenu"));
        QVERIFY(menu);
        QAction *english = actionNamed(menu, QStringLiteral("English (built in)"));
        QVERIFY(english);
        QVERIFY(english->isCheckable());
        QVERIFY(english->isChecked());
        QAction *testish = actionNamed(menu, QStringLiteral("Testish"));
        QVERIFY(testish);
        QVERIFY(!testish->isChecked());
        // default.txt is not listed again under its own name.
        int testishCount = 0;
        for (QAction *action : menu->actions())
            testishCount += action->text() == QStringLiteral("Testish") ? 1 : 0;
        QCOMPARE(testishCount, 1);
    }

    void savedLanguageIsChecked()
    {
        m_settings->setLanguageFile(QStringLiteral("xx.txt"));
        app::MainWindow window(*m_settings);
        auto *menu = window.findChild<QMenu *>(QStringLiteral("languageMenu"));
        QVERIFY(menu);
        QVERIFY(actionNamed(menu, QStringLiteral("Testish"))->isChecked());
        QVERIFY(!actionNamed(menu, QStringLiteral("English (built in)"))->isChecked());
    }

    void choosingLanguageSavesIt()
    {
        app::MainWindow window(*m_settings);
        auto *menu = window.findChild<QMenu *>(QStringLiteral("languageMenu"));
        QVERIFY(menu);
        QSignalSpy restarts(&window, &app::MainWindow::restartRequested);
        answerRestart(&window, false);
        actionNamed(menu, QStringLiteral("Testish"))->trigger();
        QVERIFY(m_asked);
        QCOMPARE(restarts.size(), 0);
        QCOMPARE(m_settings->languageFile(), QStringLiteral("xx.txt"));
        QVERIFY(!actionNamed(menu, QStringLiteral("English (built in)"))->isChecked());
        // Saved to the file, not only in memory.
        QCOMPARE(core::Settings(m_settings->fileName()).languageFile(), QStringLiteral("xx.txt"));
        QVERIFY2(window.statusBar()->currentMessage().contains(QStringLiteral("restart")),
                 qPrintable(window.statusBar()->currentMessage()));

        answerRestart(&window, false);
        actionNamed(menu, QStringLiteral("English (built in)"))->trigger();
        QCOMPARE(m_settings->languageFile(), QStringLiteral("default.txt"));
    }

    void restartNowKeepsThePlace()
    {
        // PeaZip's language needs a restart too; CeaZip offers it at once,
        // back where the window was.
        const QString folder = m_dir->filePath(QStringLiteral("here"));
        QVERIFY(QDir().mkpath(folder));
        app::MainWindow window(*m_settings);
        window.navigate(core::diskLocation(folder));
        QSignalSpy restarts(&window, &app::MainWindow::restartRequested);
        answerRestart(&window, true);
        auto *menu = window.findChild<QMenu *>(QStringLiteral("languageMenu"));
        actionNamed(menu, QStringLiteral("Testish"))->trigger();
        QVERIFY(m_asked);
        QVERIFY2(m_question.contains(QStringLiteral("Testish")), qPrintable(m_question));
        QCOMPARE(restarts.size(), 1);
        QCOMPARE(restarts.first().first().toStringList(), QStringList{folder});
        // Saved first, so the new CeaZip reads it.
        QCOMPARE(core::Settings(m_settings->fileName()).languageFile(), QStringLiteral("xx.txt"));
    }

    void questionIsInTheLanguageShown()
    {
        // In PeaZip's words, so its language files translate it: a reader
        // of the language in use can answer it.
        const QString folder = m_data.filePath(QStringLiteral("CeaZip/lang"));
        QFile yy(folder + QStringLiteral("/yy.txt"));
        QVERIFY(yy.open(QIODevice::WriteOnly));
        yy.write("=== PeaZip language file ===\nYish\n11.5\nby\nby\n20261210\n\n"
                 "=== PeaZip text group ===\n\n"
                 "txt_restartrequired2: needs a restartish\n"
                 "txt_6_5_yes: Yish\n"
                 "txt_no: Nish\n"
                 "=== end PeaZip text group ===\n\n"
                 "=== PeaLauncher text group ===\n\n=== end PeaLauncher text group ===\n");
        yy.close();
        const auto translator = app::translatorFor(QStringLiteral("yy.txt"), {folder});
        QVERIFY(translator);
        QCoreApplication::installTranslator(translator.get());
        m_settings->setLanguageFile(QStringLiteral("yy.txt"));
        {
            app::MainWindow window(*m_settings);
            answerRestart(&window, false);
            auto *menu = window.findChild<QMenu *>(QStringLiteral("languageMenu"));
            actionNamed(menu, QStringLiteral("Testish"))->trigger();
            QVERIFY(m_asked);
        }
        QCoreApplication::removeTranslator(translator.get());
        QFile::remove(folder + QStringLiteral("/yy.txt"));
        QVERIFY2(m_question.contains(QStringLiteral("needs a restartish")), qPrintable(m_question));
        QVERIFY2(m_buttons.contains(QStringLiteral("&Yish")) || m_buttons.contains(QStringLiteral("Yish")),
                 qPrintable(m_buttons.join(QLatin1Char('|'))));
        QVERIFY2(m_buttons.contains(QStringLiteral("&Nish")) || m_buttons.contains(QStringLiteral("Nish")),
                 qPrintable(m_buttons.join(QLatin1Char('|'))));
    }

    void choosingTheCurrentLanguageAsksNothing()
    {
        app::MainWindow window(*m_settings);
        QSignalSpy restarts(&window, &app::MainWindow::restartRequested);
        answerRestart(&window, true);
        auto *menu = window.findChild<QMenu *>(QStringLiteral("languageMenu"));
        actionNamed(menu, QStringLiteral("English (built in)"))->trigger();
        QTest::qWait(100);
        QVERIFY(!m_asked);
        QCOMPARE(restarts.size(), 0);
    }

private:
    // Answers the next restart question with Restart or Later.
    void answerRestart(QObject *owner, bool restart)
    {
        m_asked = false;
        m_question.clear();
        testsupport::whenShown<QMessageBox>(owner, [this, restart](QMessageBox *box) {
            m_asked = true;
            m_question = box->text() + box->informativeText();
            QStringList buttons;
            for (QAbstractButton *button : box->buttons())
                buttons << button->text();
            m_buttons = buttons;
            if (QAbstractButton *answer = box->button(restart ? QMessageBox::Yes : QMessageBox::No))
                answer->click();
            else
                box->reject();
        });
    }

    QStringList m_buttons;
    bool m_asked = false;
    QString m_question;
    QTemporaryDir m_data;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<core::Settings> m_settings;
};

QTEST_MAIN(TestLanguageMenu)
#include "tst_languagemenu.moc"
