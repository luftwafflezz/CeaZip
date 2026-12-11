// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/PasswordDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/PasswordDialog.h"

#include <QCheckBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip;

class TestPasswordDialog : public QObject
{
    Q_OBJECT

private slots:
    void passwordOnly()
    {
        app::PasswordDialog dialog(QStringLiteral("a.7z is encrypted."));
        QVERIFY(child<QLabel>(dialog, "prompt")->text().contains(QStringLiteral("a.7z")));
        auto *password = child<QLineEdit>(dialog, "password");
        QCOMPARE(password->echoMode(), QLineEdit::Password);
        password->setText(QStringLiteral("pw"));
        QCOMPARE(dialog.secret(), std::optional<core::Secret>(core::Secret{QStringLiteral("pw"), {}, {}}));
    }

    void showPassword()
    {
        app::PasswordDialog dialog{QString()};
        child<QCheckBox>(dialog, "showPassword")->setChecked(true);
        QCOMPARE(child<QLineEdit>(dialog, "password")->echoMode(), QLineEdit::Normal);
        child<QCheckBox>(dialog, "showPassword")->setChecked(false);
        QCOMPARE(child<QLineEdit>(dialog, "password")->echoMode(), QLineEdit::Password);
    }

    void startsWithWhatWasTried()
    {
        app::PasswordDialog dialog{QString()};
        dialog.setSecret(core::Secret{QStringLiteral("old"), QStringLiteral("/k"), QStringLiteral("h")});
        QCOMPARE(child<QLineEdit>(dialog, "password")->text(), QStringLiteral("old"));
        QCOMPARE(child<QLineEdit>(dialog, "keyfile")->text(), QStringLiteral("/k"));
    }

    void keyfile()
    {
        QTemporaryDir dir;
        const QString key = dir.filePath(QStringLiteral("key"));
        QFile file(key);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("abc") == 3);
        file.close();
        app::PasswordDialog dialog{QString()};
        child<QLineEdit>(dialog, "keyfile")->setText(key);
        QCOMPARE(dialog.secret(), core::makeSecret(QString(), key));
    }

    // A keyfile that cannot be read: said, and the dialog stays open.
    void unreadableKeyfileStaysOpen()
    {
        app::PasswordDialog dialog{QString()};
        child<QLineEdit>(dialog, "keyfile")->setText(QStringLiteral("/nonexistent/key"));
        QCOMPARE(dialog.secret(), std::nullopt);
        dialog.show();
        dialog.accept();
        QVERIFY(dialog.isVisible());
        QVERIFY(child<QLabel>(dialog, "problem")->text().contains(QStringLiteral("keyfile")));
        child<QLineEdit>(dialog, "keyfile")->clear();
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
    }

private:
    template <typename T>
    static T *child(const QWidget &parent, const char *name)
    {
        T *found = parent.findChild<T *>(QLatin1String(name));
        if (!found)
            qFatal("no %s", name);
        return found;
    }
};

QTEST_MAIN(TestPasswordDialog)
#include "tst_passworddialog.moc"
