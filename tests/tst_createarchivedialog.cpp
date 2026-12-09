// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the Create archive dialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/CreateArchiveDialog.h"

#include "core/Settings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>

#include "WindowTestSupport.h"

using namespace ceazip;
using core::ArchiveType;
using core::CompressionLevel;
using testsupport::writeFile;

class TestCreateArchiveDialog : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_tmp = std::make_unique<QTemporaryDir>();
        QVERIFY(m_tmp->isValid());
        writeFile(path("notes.txt"), "notes\n");
        writeFile(path("b.txt"), "b\n");
        QVERIFY(QDir().mkpath(path("photos")));
        m_settings = std::make_unique<core::Settings>(path("CeaZip.conf"));
    }

    void cleanup()
    {
        m_settings.reset();
        m_tmp.reset();
    }

    void defaultsForOneFile()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        QCOMPARE(child<QLineEdit>(dialog, "name")->text(), QStringLiteral("notes"));
        QCOMPARE(child<QLineEdit>(dialog, "folder")->text(), m_tmp->path());
        QCOMPARE(child<QComboBox>(dialog, "type")->currentText(), QStringLiteral("7z"));
        QCOMPARE(child<QComboBox>(dialog, "level")->currentText(), QStringLiteral("Normal"));
        QCOMPARE(child<QComboBox>(dialog, "method")->currentText(), QStringLiteral("LZMA2"));
        QCOMPARE(dialog.archivePath(), path("notes.7z"));
        QCOMPARE(dialog.problem(), QString());
        const core::SevenZipAddOptions options = dialog.options();
        QCOMPARE(options.type, ArchiveType::SevenZip);
        QCOMPARE(options.level, CompressionLevel::Normal);
        QVERIFY(options.solid);
        QVERIFY(!options.encrypt);
        QCOMPARE(options.volumeSize, qint64(0));
    }

    void severalItemsAreNamedAfterTheirFolder()
    {
        app::CreateArchiveDialog dialog({path("notes.txt"), path("photos")}, *m_settings);
        QCOMPARE(child<QLineEdit>(dialog, "name")->text(), QDir(m_tmp->path()).dirName());
    }

    void typeChangesMethodsAndName()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        auto *type = child<QComboBox>(dialog, "type");
        auto *method = child<QComboBox>(dialog, "method");
        type->setCurrentText(QStringLiteral("zip"));
        QCOMPARE(method->currentText(), QStringLiteral("Deflate"));
        QVERIFY(method->isEnabled());
        QCOMPARE(dialog.archivePath(), path("notes.zip"));
        // gzip keeps the file's whole name, while the name is the default.
        type->setCurrentText(QStringLiteral("gzip"));
        QVERIFY(!method->isEnabled());
        QCOMPARE(dialog.archivePath(), path("notes.txt.gz"));
        // A name typed by the user stays.
        child<QLineEdit>(dialog, "name")->setText(QStringLiteral("mine"));
        type->setCurrentText(QStringLiteral("7z"));
        QCOMPARE(dialog.archivePath(), path("mine.7z"));
    }

    void encryptionOnlyWhereTheTypeHasIt()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        auto *type = child<QComboBox>(dialog, "type");
        auto *password = child<QLineEdit>(dialog, "password");
        QVERIFY(password->isEnabled());
        QVERIFY(child<QCheckBox>(dialog, "encryptNames")->isEnabled());
        type->setCurrentText(QStringLiteral("zip"));
        QVERIFY(!child<QCheckBox>(dialog, "encryptNames")->isEnabled());
        QVERIFY(child<QCheckBox>(dialog, "zipAes")->isEnabled());
        type->setCurrentText(QStringLiteral("tar"));
        QVERIFY(!password->isEnabled());
        QVERIFY(!child<QComboBox>(dialog, "level")->isEnabled());
        QVERIFY(!child<QCheckBox>(dialog, "solid")->isEnabled());
    }

    void passwordOptions()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QLineEdit>(dialog, "password")->setText(QStringLiteral("pw"));
        QVERIFY(!dialog.problem().isEmpty()); // Not confirmed yet.
        child<QLineEdit>(dialog, "confirmPassword")->setText(QStringLiteral("pw"));
        QCOMPARE(dialog.problem(), QString());
        child<QCheckBox>(dialog, "encryptNames")->setChecked(true);
        const core::SevenZipAddOptions options = dialog.options();
        QVERIFY(options.encrypt);
        QVERIFY(options.encryptNames);
        QCOMPARE(dialog.password(), QStringLiteral("pw"));
    }

    void problems()
    {
        app::CreateArchiveDialog dialog({path("notes.txt"), path("b.txt")}, *m_settings);
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("xz"));
        QVERIFY(dialog.problem().contains(QStringLiteral("single file")));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("7z"));
        QCOMPARE(dialog.problem(), QString());
        child<QLineEdit>(dialog, "name")->setText(QString());
        QVERIFY(!dialog.problem().isEmpty());
        child<QLineEdit>(dialog, "name")->setText(QStringLiteral("a/b"));
        QVERIFY(!dialog.problem().isEmpty());
        child<QLineEdit>(dialog, "name")->setText(QStringLiteral("ok"));
        child<QLineEdit>(dialog, "folder")->setText(path("missing"));
        QVERIFY(!dialog.problem().isEmpty());
        // Accepting with a problem shows it and stays open.
        dialog.show();
        dialog.accept();
        QVERIFY(dialog.isVisible());
        QVERIFY(!child<QLabel>(dialog, "problem")->text().isEmpty());
        QCOMPARE(dialog.result(), int(QDialog::Rejected));
    }

    void existingArchiveIsNotReused()
    {
        // 7-Zip would add to it; PeaZip picks a new name instead.
        writeFile(path("notes.7z"), "taken\n");
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        QCOMPARE(dialog.archivePath(), path("notes - 1.7z"));
    }

    void splitting()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        auto *split = child<QComboBox>(dialog, "split");
        auto *size = child<QSpinBox>(dialog, "volumeSize");
        auto *unit = child<QComboBox>(dialog, "volumeUnit");
        QVERIFY(!size->isEnabled());
        split->setCurrentText(QStringLiteral("CD 700 MB"));
        QCOMPARE(dialog.options().volumeSize, 700LL * 1024 * 1024);
        split->setCurrentIndex(1); // Custom size.
        QVERIFY(size->isEnabled());
        size->setValue(3);
        unit->setCurrentText(QStringLiteral("MB"));
        QCOMPARE(dialog.options().volumeSize, 3LL * 1024 * 1024);
    }

    void rememberedSingleFileTypeFallsBack()
    {
        m_settings->setCreateType(ArchiveType::Xz);
        app::CreateArchiveDialog several({path("notes.txt"), path("b.txt")}, *m_settings);
        QCOMPARE(child<QComboBox>(several, "type")->currentText(), QStringLiteral("7z"));
        app::CreateArchiveDialog one({path("notes.txt")}, *m_settings);
        QCOMPARE(child<QComboBox>(one, "type")->currentText(), QStringLiteral("xz"));
    }

    void nameTypedWithItsExtension()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("zip"));
        child<QLineEdit>(dialog, "name")->setText(QStringLiteral("backup.zip"));
        QCOMPARE(dialog.archivePath(), path("backup.zip"));
    }

    void passwordTheTypeCannotKeep()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QLineEdit>(dialog, "password")->setText(QStringLiteral("pw"));
        child<QLineEdit>(dialog, "confirmPassword")->setText(QStringLiteral("pw"));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("tar"));
        QVERIFY(dialog.problem().contains(QStringLiteral("password")));
    }

    void volumesHaveAMinimum()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QComboBox>(dialog, "split")->setCurrentIndex(1);
        auto *unit = child<QComboBox>(dialog, "volumeUnit");
        QCOMPARE(unit->findText(QStringLiteral("B")), -1);
        child<QSpinBox>(dialog, "volumeSize")->setValue(0);
        unit->setCurrentText(QStringLiteral("KB"));
        QVERIFY(dialog.options().volumeSize >= 1024);
    }

    void remembersChoices()
    {
        {
            app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
            child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("zip"));
            child<QComboBox>(dialog, "level")->setCurrentText(QStringLiteral("Ultra"));
            child<QComboBox>(dialog, "method")->setCurrentText(QStringLiteral("BZip2"));
            dialog.accept();
            QCOMPARE(dialog.result(), int(QDialog::Accepted));
        }
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        QCOMPARE(child<QComboBox>(dialog, "type")->currentText(), QStringLiteral("zip"));
        QCOMPARE(child<QComboBox>(dialog, "level")->currentText(), QStringLiteral("Ultra"));
        QCOMPARE(child<QComboBox>(dialog, "method")->currentText(), QStringLiteral("BZip2"));
    }

private:
    QString path(const QString &name) const { return m_tmp->filePath(name); }

    template <typename T>
    static T *child(const QWidget &parent, const char *name)
    {
        T *found = parent.findChild<T *>(QLatin1String(name));
        if (!found)
            qFatal("no child %s", name);
        return found;
    }

    std::unique_ptr<QTemporaryDir> m_tmp;
    std::unique_ptr<core::Settings> m_settings;
};

QTEST_MAIN(TestCreateArchiveDialog)
#include "tst_createarchivedialog.moc"
