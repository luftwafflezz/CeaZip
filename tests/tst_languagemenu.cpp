// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the main window's Language menu
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/MainWindow.h"

#include "core/Settings.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QMenu>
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
        actionNamed(menu, QStringLiteral("Testish"))->trigger();
        QCOMPARE(m_settings->languageFile(), QStringLiteral("xx.txt"));
        QVERIFY(!actionNamed(menu, QStringLiteral("English (built in)"))->isChecked());
        // Saved to the file, not only in memory.
        QCOMPARE(core::Settings(m_settings->fileName()).languageFile(), QStringLiteral("xx.txt"));
        QVERIFY2(window.statusBar()->currentMessage().contains(QStringLiteral("restart")),
                 qPrintable(window.statusBar()->currentMessage()));

        actionNamed(menu, QStringLiteral("English (built in)"))->trigger();
        QCOMPARE(m_settings->languageFile(), QStringLiteral("default.txt"));
    }

private:
    QTemporaryDir m_data;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<core::Settings> m_settings;
};

QTEST_MAIN(TestLanguageMenu)
#include "tst_languagemenu.moc"
