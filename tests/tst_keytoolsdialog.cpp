// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/KeyToolsDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/KeyToolsDialog.h"
#include "core/Secret.h"

#include "WindowTestSupport.h"

#include <QCheckBox>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip;

class TestKeyToolsDialog : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_watchers = std::make_unique<QObject>(); }
    void cleanup() { m_watchers.reset(); }

    // unitkf's "Suggest password": 4 to 64 characters, 12 at first.
    void suggestsPasswords()
    {
        app::KeyToolsDialog dialog;
        auto *length = dialog.findChild<QSpinBox *>(QStringLiteral("length"));
        QCOMPARE(length->value(), 12);
        QCOMPARE(length->minimum(), 4);
        QCOMPARE(length->maximum(), 64);
        length->setValue(30);
        dialog.findChild<QCheckBox *>(QStringLiteral("lettersAndDigits"))->setChecked(true);
        dialog.findChild<QPushButton *>(QStringLiteral("suggest"))->click();
        const QString password = dialog.findChild<QLineEdit *>(QStringLiteral("password"))->text();
        QCOMPARE(password.size(), 30);
        for (QChar c : password)
            QVERIFY(c.isLetterOrNumber());
    }

    // "Create keyfile": 256 random bytes where the user says.
    void createsKeyfile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("my.key"));
        app::KeyToolsDialog dialog;
        dialog.show();
        testsupport::whenShown<QFileDialog>(m_watchers.get(), [&path](QFileDialog *files) {
            // Typed into its name field, as a user does.
            files->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(path);
            static_cast<QDialog *>(files)->accept();
        });
        dialog.findChild<QPushButton *>(QStringLiteral("createKeyfile"))->click();
        QTRY_VERIFY(QFile::exists(path));
        QCOMPARE(QFileInfo(path).size(), 256);
    }

    // "Password from hash": the file's hash as CeaZip puts it before a
    // password (core::keyfileHash), to use as a password elsewhere.
    void passwordFromHash()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("photo.jpg"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("some bytes") == 10);
        file.close();
        app::KeyToolsDialog dialog;
        dialog.show();
        testsupport::whenShown<QFileDialog>(m_watchers.get(), [&path](QFileDialog *files) {
            // Typed into its name field, as a user does.
            files->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(path);
            static_cast<QDialog *>(files)->accept();
        });
        dialog.findChild<QPushButton *>(QStringLiteral("fromFile"))->click();
        QTRY_COMPARE(dialog.findChild<QLineEdit *>(QStringLiteral("hashPassword"))->text(), *core::keyfileHash(path));
    }

private:
    std::unique_ptr<QObject> m_watchers;
};

QTEST_MAIN(TestKeyToolsDialog)
#include "tst_keytoolsdialog.moc"
