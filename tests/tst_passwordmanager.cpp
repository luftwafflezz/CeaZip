// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/PasswordManagerDialog and the saved passwords in
// app/PasswordDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/PasswordDialog.h"
#include "app/PasswordManagerDialog.h"
#include "core/Secret.h"
#include "pea/PasswordList.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using namespace ceazip;

class TestPasswordManager : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_dir.emplace();
        QVERIFY(m_dir->isValid());
    }

    // No list yet: a master password, confirmed, starts an empty one,
    // written on OK.
    void createsAList()
    {
        app::PasswordManagerDialog dialog(list());
        QVERIFY(!table(dialog)->isEnabled());
        setMaster(dialog, QStringLiteral("master"), QStringLiteral("typo"));
        click(dialog, "unlock");
        QVERIFY(!table(dialog)->isEnabled());
        QVERIFY(status(dialog).contains(QStringLiteral("match")));
        setMaster(dialog, QStringLiteral("master"), QStringLiteral("master"));
        click(dialog, "unlock");
        QVERIFY(table(dialog)->isEnabled());
        add(dialog, QStringLiteral("pw1"), QStringLiteral("mail"));
        add(dialog, QStringLiteral("pw2"), QString());
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        const pea::PasswordListResult read = pea::readPasswordList(list(), QStringLiteral("master"));
        QCOMPARE(read.status, pea::PasswordListStatus::Ok);
        QCOMPARE(read.entries, (QList<pea::PasswordEntry>{{QStringLiteral("pw1"), QStringLiteral("mail")},
                                                          {QStringLiteral("pw2"), QString()}}));
        QCOMPARE(dialog.entries(), read.entries);
    }

    void emptyMasterIsRefused()
    {
        app::PasswordManagerDialog dialog(list());
        click(dialog, "unlock");
        QVERIFY(!table(dialog)->isEnabled());
        QVERIFY(!status(dialog).isEmpty());
    }

    void opensAList()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("master"),
                                       {{QStringLiteral("secret"), QStringLiteral("bank")}}));
        app::PasswordManagerDialog dialog(list());
        QVERIFY(!dialog.findChild<QLineEdit *>(QStringLiteral("confirmMaster"))->isVisible());
        setMaster(dialog, QStringLiteral("wrong"), QString());
        click(dialog, "unlock");
        QVERIFY(!table(dialog)->isEnabled());
        QVERIFY(status(dialog).contains(QStringLiteral("Wrong")));
        QCOMPARE(dialog.entries(), std::nullopt);
        setMaster(dialog, QStringLiteral("master"), QString());
        click(dialog, "unlock");
        QVERIFY(table(dialog)->isEnabled());
        QCOMPARE(table(dialog)->rowCount(), 1);
        QCOMPARE(table(dialog)->item(0, 1)->text(), QStringLiteral("bank"));
        QCOMPARE(dialog.entries(), (QList<pea::PasswordEntry>{{QStringLiteral("secret"), QStringLiteral("bank")}}));
    }

    // Passwords show as dots unless asked for.
    void passwordsAreHidden()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("m"), {{QStringLiteral("secret"), QString()}}));
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        auto *widget = qobject_cast<QLineEdit *>(table(dialog)->cellWidget(0, 0));
        QVERIFY(widget);
        QCOMPARE(widget->text(), QStringLiteral("secret"));
        QCOMPARE(widget->echoMode(), QLineEdit::Password);
        dialog.findChild<QCheckBox *>(QStringLiteral("showPasswords"))->setChecked(true);
        QCOMPARE(widget->echoMode(), QLineEdit::Normal);
    }

    void removesEntries()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("m"),
                                       {{QStringLiteral("a"), QString()}, {QStringLiteral("b"), QString()}}));
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        table(dialog)->setCurrentCell(0, 1);
        click(dialog, "remove");
        dialog.accept();
        QCOMPARE(pea::readPasswordList(list(), QStringLiteral("m")).entries,
                 (QList<pea::PasswordEntry>{{QStringLiteral("b"), QString()}}));
    }

    void masterKeyfile()
    {
        const QString key = m_dir->filePath(QStringLiteral("key"));
        QFile file(key);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("k") == 1);
        file.close();
        const QString combined = core::makeSecret(QStringLiteral("m"), key)->combined();
        QVERIFY(pea::writePasswordList(list(), combined, {{QStringLiteral("a"), QString()}}));
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        QVERIFY(!table(dialog)->isEnabled());
        dialog.findChild<QLineEdit *>(QStringLiteral("masterKeyfile"))->setText(key);
        click(dialog, "unlock");
        QVERIFY(table(dialog)->isEnabled());
    }

    // Another master password, confirmed, is used from the next save.
    void changesTheMasterPassword()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("old"), {{QStringLiteral("a"), QString()}}));
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("old"), QString());
        click(dialog, "unlock");
        QVERIFY(dialog.findChild<QLineEdit *>(QStringLiteral("confirmMaster"))->isEnabled());
        setMaster(dialog, QStringLiteral("new"), QStringLiteral("nwe"));
        dialog.show();
        dialog.accept();
        QVERIFY(dialog.isVisible()); // Not confirmed.
        setMaster(dialog, QStringLiteral("new"), QStringLiteral("new"));
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QCOMPARE(pea::readPasswordList(list(), QStringLiteral("old")).status, pea::PasswordListStatus::WrongPassword);
        QCOMPARE(pea::readPasswordList(list(), QStringLiteral("new")).entries,
                 (QList<pea::PasswordEntry>{{QStringLiteral("a"), QString()}}));
    }

    // Cancel writes nothing.
    void cancelKeepsTheFile()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("m"), {{QStringLiteral("a"), QString()}}));
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        add(dialog, QStringLiteral("b"), QString());
        dialog.reject();
        QCOMPARE(pea::readPasswordList(list(), QStringLiteral("m")).entries,
                 (QList<pea::PasswordEntry>{{QStringLiteral("a"), QString()}}));
        QCOMPARE(dialog.entries(), (QList<pea::PasswordEntry>{{QStringLiteral("a"), QString()}}));
    }

    void damagedListIsShownWithAWarning()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("m"), {{QStringLiteral("a"), QStringLiteral("x")}}));
        QFile file(list());
        QVERIFY(file.open(QIODevice::ReadWrite));
        file.seek(file.size() - 1);
        char last = 0;
        file.getChar(&last);
        file.seek(file.size() - 1);
        file.putChar(char(last ^ 1));
        file.close();
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        QVERIFY(table(dialog)->isEnabled());
        QCOMPARE(table(dialog)->rowCount(), 1);
        QVERIFY(status(dialog).contains(QStringLiteral("damaged")));
    }

    // OK over a damaged list keeps what was there as pm.damaged first.
    void damagedListIsBackedUp()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("m"), {{QStringLiteral("a"), QStringLiteral("x")}}));
        QFile file(list());
        QVERIFY(file.open(QIODevice::ReadWrite));
        const QByteArray before = file.readAll();
        file.seek(file.size() - 1);
        file.putChar(char(before.back() ^ 1));
        file.close();
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray damaged = file.readAll();
        file.close();
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        // Cancel: nothing to offer the password prompt.
        QCOMPARE(dialog.entries(), std::nullopt);
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QFile backup(list() + QStringLiteral(".damaged"));
        QVERIFY(backup.open(QIODevice::ReadOnly));
        QCOMPARE(backup.readAll(), damaged);
        QCOMPARE(pea::readPasswordList(list(), QStringLiteral("m")).status, pea::PasswordListStatus::Ok);
    }

    // Another keyfile re-keys the list: asked for with a second OK.
    void keyfileChangeIsConfirmed()
    {
        const QString key = m_dir->filePath(QStringLiteral("key"));
        QFile file(key);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("k") == 1);
        file.close();
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("m"), {{QStringLiteral("a"), QString()}}));
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        dialog.findChild<QLineEdit *>(QStringLiteral("masterKeyfile"))->setText(key);
        dialog.show();
        dialog.accept();
        QVERIFY(dialog.isVisible());
        QVERIFY(status(dialog).contains(QStringLiteral("keyfile")));
        QCOMPARE(pea::readPasswordList(list(), QStringLiteral("m")).status, pea::PasswordListStatus::Ok);
        dialog.accept();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QCOMPARE(pea::readPasswordList(list(), core::makeSecret(QStringLiteral("m"), key)->combined()).status,
                 pea::PasswordListStatus::Ok);
    }

    void clearingTheKeyfileIsConfirmed()
    {
        const QString key = m_dir->filePath(QStringLiteral("key"));
        QFile file(key);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("k") == 1);
        file.close();
        const QString combined = core::makeSecret(QStringLiteral("m"), key)->combined();
        QVERIFY(pea::writePasswordList(list(), combined, {{QStringLiteral("a"), QString()}}));
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QString());
        dialog.findChild<QLineEdit *>(QStringLiteral("masterKeyfile"))->setText(key);
        click(dialog, "unlock");
        dialog.findChild<QLineEdit *>(QStringLiteral("masterKeyfile"))->clear();
        dialog.show();
        dialog.accept();
        QVERIFY(dialog.isVisible());
        QCOMPARE(pea::readPasswordList(list(), combined).status, pea::PasswordListStatus::Ok);
    }

    // A list copied in while the dialog was open is opened, not replaced.
    void listAppearingMeanwhileIsNotReplaced()
    {
        app::PasswordManagerDialog dialog(list());
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("theirs"), {{QStringLiteral("a"), QString()}}));
        setMaster(dialog, QStringLiteral("mine"), QStringLiteral("mine"));
        click(dialog, "unlock");
        QVERIFY(!table(dialog)->isEnabled());
        setMaster(dialog, QStringLiteral("theirs"), QString());
        click(dialog, "unlock");
        QVERIFY(table(dialog)->isEnabled());
        QCOMPARE(table(dialog)->rowCount(), 1);
    }

    void okIsTheDefaultOnceOpen()
    {
        QVERIFY(pea::writePasswordList(list(), QStringLiteral("m"), {}));
        app::PasswordManagerDialog dialog(list());
        auto *unlock = dialog.findChild<QPushButton *>(QStringLiteral("unlock"));
        QVERIFY(unlock->isDefault());
        setMaster(dialog, QStringLiteral("m"), QString());
        click(dialog, "unlock");
        QPushButton *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(ok->isDefault());
    }

    void notAListIsNotOverwritten()
    {
        QFile file(list());
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(QByteArray(64, 'x')) == 64);
        file.close();
        app::PasswordManagerDialog dialog(list());
        setMaster(dialog, QStringLiteral("m"), QStringLiteral("m"));
        click(dialog, "unlock");
        QVERIFY(!table(dialog)->isEnabled());
        QVERIFY(status(dialog).contains(QStringLiteral("not")));
    }

    // The password prompt offers the saved passwords.
    void promptOffersSavedPasswords()
    {
        app::PasswordDialog prompt{QString()};
        auto *saved = prompt.findChild<QToolButton *>(QStringLiteral("savedPasswords"));
        QVERIFY(saved);
        QVERIFY(!saved->isEnabled());
        prompt.setSavedPasswords({{QStringLiteral("one"), QStringLiteral("mail")}, {QStringLiteral("two"), QString()},
                                  {QStringLiteral("three"), QStringLiteral("a\tb")}});
        QVERIFY(saved->isEnabled());
        const QList<QAction *> actions = saved->menu()->actions();
        QCOMPARE(actions.size(), 3);
        QCOMPARE(actions.at(2)->text(), QStringLiteral("a b")); // A tab would start the shortcut column.
        QCOMPARE(actions.at(0)->text(), QStringLiteral("mail"));
        QVERIFY(!actions.at(1)->text().contains(QStringLiteral("two"))); // Not shown.
        actions.at(1)->trigger();
        QCOMPARE(prompt.secret()->password, QStringLiteral("two"));
    }

private:
    QString list() const { return m_dir->filePath(QStringLiteral("pm")); }
    static QTableWidget *table(const QWidget &dialog)
    {
        return dialog.findChild<QTableWidget *>(QStringLiteral("entries"));
    }
    static QString status(const QWidget &dialog)
    {
        return dialog.findChild<QLabel *>(QStringLiteral("status"))->text();
    }
    static void setMaster(const QWidget &dialog, const QString &password, const QString &confirm)
    {
        dialog.findChild<QLineEdit *>(QStringLiteral("masterPassword"))->setText(password);
        dialog.findChild<QLineEdit *>(QStringLiteral("confirmMaster"))->setText(confirm);
    }
    static void click(const QWidget &dialog, const char *name)
    {
        auto *button = dialog.findChild<QAbstractButton *>(QLatin1String(name));
        if (!button)
            qFatal("no %s", name);
        button->click();
    }
    static void add(const QWidget &dialog, const QString &password, const QString &description)
    {
        click(dialog, "add");
        QTableWidget *entries = table(dialog);
        const int row = entries->rowCount() - 1;
        qobject_cast<QLineEdit *>(entries->cellWidget(row, 0))->setText(password);
        entries->item(row, 1)->setText(description);
    }

    std::optional<QTemporaryDir> m_dir;
};

QTEST_MAIN(TestPasswordManager)
#include "tst_passwordmanager.moc"
