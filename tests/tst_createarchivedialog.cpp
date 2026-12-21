// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the Create archive dialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/CreateArchiveDialog.h"

#include "core/Secret.h"
#include "core/Settings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QStandardPaths>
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
        // Off unless asked: ZipCrypto opens everywhere.
        QVERIFY(!child<QCheckBox>(dialog, "zipAes")->isChecked());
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
        QCOMPARE(dialog.secret()->password, QStringLiteral("pw"));
        QCOMPARE(dialog.secret()->combined(), QStringLiteral("pw"));
    }

    // A keyfile, with or without a password: its hash goes before the
    // password for 7z and zip (PeaZip's prepend_keyfile); PEA takes the
    // keyfile itself, with a password.
    void keyfiles()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        auto *keyfile = child<QLineEdit>(dialog, "keyfile");
        QVERIFY(keyfile->isEnabled());
        keyfile->setText(path("b.txt"));
        QCOMPARE(dialog.problem(), QString());
        QVERIFY(dialog.options().encrypt);
        const std::optional<core::Secret> b = core::makeSecret(QString(), path("b.txt"));
        QVERIFY(b);
        QCOMPARE(dialog.secret(), b);
        QCOMPARE(dialog.secret()->combined(), b->keyfileHash);

        keyfile->setText(path("missing"));
        QVERIFY2(dialog.problem().contains(QStringLiteral("keyfile")), qPrintable(dialog.problem()));

        keyfile->setText(path("b.txt"));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("pea"));
        // A keyfile only, as PeaZip allows ("default" is the password).
        QCOMPARE(dialog.problem(), QString());
        child<QLineEdit>(dialog, "password")->setText(QStringLiteral("pw"));
        child<QLineEdit>(dialog, "confirmPassword")->setText(QStringLiteral("pw"));
        QCOMPARE(dialog.problem(), QString());
        QCOMPARE(dialog.options().keyfile, path("b.txt"));
        const QString command = child<QPlainTextEdit>(dialog, "command")->toPlainText();
        QVERIFY2(command.contains(QStringLiteral(" SRIATS STDIN ") + path("b.txt") + QStringLiteral(" FROMCL ")),
                 qPrintable(command));

        // Review finding: PeaZip cannot open a cascade over 128 bytes of key
        // material (password, header, keyfile): EAX256 then.
        child<QLineEdit>(dialog, "password")->setText(QString(107, QLatin1Char('p')));
        child<QLineEdit>(dialog, "confirmPassword")->setText(QString(107, QLatin1Char('p')));
        keyfile->clear();
        QVERIFY2(child<QPlainTextEdit>(dialog, "command")->toPlainText().contains(QStringLiteral(" EAX256 STDIN NOKEYFILE ")),
                 qPrintable(child<QPlainTextEdit>(dialog, "command")->toPlainText()));
        // A keyfile alone: "default" (7) + 22 + the keyfile. 99 bytes fit,
        // 100 do not; a pipe or device gives 2048, whatever its size says.
        child<QLineEdit>(dialog, "password")->clear();
        child<QLineEdit>(dialog, "confirmPassword")->clear();
        writeFile(path("k99"), QByteArray(99, 'k'));
        writeFile(path("k100"), QByteArray(100, 'k'));
        const auto mode = [&dialog]() {
            const QString shown = child<QPlainTextEdit>(dialog, "command")->toPlainText();
            return shown.contains(QStringLiteral(" SRIATS ")) ? QStringLiteral("SRIATS")
                   : shown.contains(QStringLiteral(" EAX256 ")) ? QStringLiteral("EAX256")
                                                                  : shown;
        };
        keyfile->setText(path("k99"));
        QCOMPARE(mode(), QStringLiteral("SRIATS"));
        keyfile->setText(path("k100"));
        QCOMPARE(mode(), QStringLiteral("EAX256"));
        QVERIFY(QFileInfo(QStringLiteral("/dev/zero")).size() == 0);
        keyfile->setText(QStringLiteral("/dev/zero"));
        QCOMPARE(mode(), QStringLiteral("EAX256"));

        child<QLineEdit>(dialog, "password")->setText(QStringLiteral("pw"));
        child<QLineEdit>(dialog, "confirmPassword")->setText(QStringLiteral("pw"));
        keyfile->setText(path("b.txt"));

        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("tar"));
        child<QLineEdit>(dialog, "password")->clear();
        child<QLineEdit>(dialog, "confirmPassword")->clear();
        QVERIFY(keyfile->isEnabled()); // Left so it can be cleared.
        QVERIFY2(dialog.problem().contains(QStringLiteral("keyfile")), qPrintable(dialog.problem()));
        keyfile->clear();
        QVERIFY(!keyfile->isEnabled());
        QCOMPARE(dialog.problem(), QString());
    }

    // Exclusions from Options > Filters go into the command; inputs with
    // wildcards cannot be told from patterns then.
    void filtersExclude()
    {
        core::Filters filters;
        filters.enabled = true;
        filters.exclude = {QStringLiteral("*.log")};
        m_settings->setFilters(filters);
        {
            app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
            QVERIFY(child<QPlainTextEdit>(dialog, "command")->toPlainText().contains(QStringLiteral("-xr!*.log")));
            QCOMPARE(dialog.options().filters, filters);
            QCOMPARE(dialog.problem(), QString());
        }
        QFile wild(path("a*b.txt"));
        QVERIFY(wild.open(QIODevice::WriteOnly));
        wild.close();
        {
            app::CreateArchiveDialog dialog({path("a*b.txt")}, *m_settings);
            QVERIFY2(dialog.problem().contains(QStringLiteral("a*b.txt")), qPrintable(dialog.problem()));
        }
        // Folders above count too: 7-Zip reads the whole path.
        QVERIFY(QDir().mkpath(path("Q?A")));
        QFile inner(path("Q?A/notes.txt"));
        QVERIFY(inner.open(QIODevice::WriteOnly));
        inner.close();
        {
            app::CreateArchiveDialog dialog({path("Q?A/notes.txt")}, *m_settings);
            QVERIFY2(dialog.problem().contains(QStringLiteral("Q?A")), qPrintable(dialog.problem()));
        }
        // Include-only patterns alone (they apply to extracting): names
        // stay names, nothing refused.
        filters.exclude.clear();
        filters.includeOnly = {QStringLiteral("*.txt")};
        m_settings->setFilters(filters);
        {
            app::CreateArchiveDialog dialog({path("a*b.txt")}, *m_settings);
            QCOMPARE(dialog.problem(), QString());
        }
        m_settings->setFilters(core::Filters{});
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
        // Review finding: "." and ".." wrote beside or above the folder
        // (UPX), or hidden "..7z" files.
        for (const char *name : {".", ".."}) {
            child<QLineEdit>(dialog, "name")->setText(QLatin1String(name));
            QVERIFY2(!dialog.problem().isEmpty(), name);
        }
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

    void streamTypes()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QComboBox>(dialog, "split")->setCurrentText(QStringLiteral("CD 700 MB"));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("zstd"));
        QCOMPARE(dialog.archivePath(), path("notes.txt.zst"));
        // One file, no method, password or volumes.
        QVERIFY(!child<QComboBox>(dialog, "method")->isEnabled());
        QVERIFY(!child<QLineEdit>(dialog, "password")->isEnabled());
        QVERIFY(!child<QComboBox>(dialog, "split")->isEnabled());
        QCOMPARE(dialog.options().volumeSize, 0);
        QCOMPARE(dialog.problem(), QString());
        const QString command = child<QPlainTextEdit>(dialog, "command")->toPlainText();
        QVERIFY2(command.section(QLatin1Char(' '), 0, 0).endsWith(QStringLiteral("zstd")),
                 qPrintable(command));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("brotli"));
        QCOMPARE(dialog.archivePath(), path("notes.txt.br"));
        app::CreateArchiveDialog several({path("notes.txt"), path("b.txt")}, *m_settings);
        child<QComboBox>(several, "type")->setCurrentText(QStringLiteral("zstd"));
        QVERIFY(!several.problem().isEmpty());
    }

    void zpaqType()
    {
        app::CreateArchiveDialog dialog({path("notes.txt"), path("b.txt")}, *m_settings);
        child<QComboBox>(dialog, "split")->setCurrentText(QStringLiteral("CD 700 MB"));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("zpaq"));
        QVERIFY(dialog.archivePath().endsWith(QStringLiteral(".zpaq")));
        // Several items; levels, but no method, password or volumes.
        QCOMPARE(dialog.problem(), QString());
        QVERIFY(child<QComboBox>(dialog, "level")->isEnabled());
        QVERIFY(!child<QComboBox>(dialog, "method")->isEnabled());
        QVERIFY(!child<QLineEdit>(dialog, "password")->isEnabled());
        QVERIFY(!child<QComboBox>(dialog, "split")->isEnabled());
        QCOMPARE(dialog.options().volumeSize, 0);
        const QString command = child<QPlainTextEdit>(dialog, "command")->toPlainText();
        QVERIFY2(command.section(QLatin1Char(' '), 0, 0).endsWith(QStringLiteral("zpaq")),
                 qPrintable(command));
        // zpaq reads * and ? in an archive name as a set of parts.
        child<QLineEdit>(dialog, "name")->setText(QStringLiteral("a*b"));
        QVERIFY(!dialog.problem().isEmpty());
        // zpaq stores a file once, under one of its names.
        QVERIFY(QFile::link(path("notes.txt"), path("link.txt")));
        app::CreateArchiveDialog twice({path("notes.txt"), path("link.txt")}, *m_settings);
        child<QComboBox>(twice, "type")->setCurrentText(QStringLiteral("zpaq"));
        QVERIFY2(twice.problem().contains(QStringLiteral("link.txt")), qPrintable(twice.problem()));
        child<QComboBox>(twice, "type")->setCurrentText(QStringLiteral("7z"));
        QCOMPARE(twice.problem(), QString());
    }

    void peaType()
    {
        app::CreateArchiveDialog dialog({path("notes.txt"), path("b.txt")}, *m_settings);
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("pea"));
        QVERIFY(dialog.archivePath().endsWith(QStringLiteral(".pea")));
        // Levels, a password and volumes; no method, solid or name hiding
        // (PEA always hides names when encrypted).
        QCOMPARE(dialog.problem(), QString());
        QVERIFY(child<QComboBox>(dialog, "level")->isEnabled());
        QVERIFY(!child<QComboBox>(dialog, "method")->isEnabled());
        QVERIFY(child<QLineEdit>(dialog, "password")->isEnabled());
        QVERIFY(!child<QCheckBox>(dialog, "encryptNames")->isEnabled());
        QVERIFY(child<QComboBox>(dialog, "split")->isEnabled());
        QString command = child<QPlainTextEdit>(dialog, "command")->toPlainText();
        QVERIFY2(command.section(QLatin1Char(' '), 0, 0).endsWith(QStringLiteral("ceazip-pea")), qPrintable(command));
        QVERIFY2(command.contains(QStringLiteral(" PEA ")), qPrintable(command));
        // PeaZip's defaults: SHA3-256 volumes, CRC32 objects, RIPEMD-160
        // stream; SRIATS (AES, Twofish, Serpent; scrypt) when encrypted.
        QVERIFY2(command.contains(QStringLiteral(" PCOMPRESS2 SHA3_256 CRC32 RIPEMD160 BATCH FROMCL ")),
                 qPrintable(command));
        child<QLineEdit>(dialog, "password")->setText(QStringLiteral("secret"));
        child<QLineEdit>(dialog, "confirmPassword")->setText(QStringLiteral("secret"));
        child<QComboBox>(dialog, "split")->setCurrentText(QStringLiteral("CD 700 MB"));
        QVERIFY(dialog.options().volumeSize > 0);
        command = child<QPlainTextEdit>(dialog, "command")->toPlainText();
        QVERIFY2(command.contains(QStringLiteral(" SRIATS STDIN NOKEYFILE FROMCL ")), qPrintable(command));
        QVERIFY2(command.contains(QString::number(dialog.options().volumeSize)), qPrintable(command));
        QVERIFY(!command.contains(QStringLiteral("secret")));
    }

    void upxType()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("upx"));
        // A new file beside the program, which is kept.
        QVERIFY(dialog.archivePath() != path("notes.txt"));
        QVERIFY(!QFile::exists(dialog.archivePath()));
        QVERIFY(dialog.archivePath().startsWith(path("notes")));
        QCOMPARE(dialog.problem(), QString());
        QVERIFY(child<QComboBox>(dialog, "level")->isEnabled());
        QVERIFY(!child<QLineEdit>(dialog, "password")->isEnabled());
        QVERIFY(!child<QComboBox>(dialog, "split")->isEnabled());
        const QString command = child<QPlainTextEdit>(dialog, "command")->toPlainText();
        QVERIFY2(command.section(QLatin1Char(' '), 0, 0).endsWith(QStringLiteral("upx")),
                 qPrintable(command));
        app::CreateArchiveDialog several({path("notes.txt"), path("b.txt")}, *m_settings);
        child<QComboBox>(several, "type")->setCurrentText(QStringLiteral("upx"));
        QVERIFY(!several.problem().isEmpty());
    }

    void showsTheCommand()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        dialog.setProgram(QStringLiteral("/usr/bin/7z"));
        auto *command = child<QPlainTextEdit>(dialog, "command");
        QVERIFY(command->isReadOnly());
        QVERIFY(command->toPlainText().startsWith(QStringLiteral("/usr/bin/7z a -t7z ")));
        QVERIFY(command->toPlainText().endsWith(path("notes.7z") + QLatin1Char(' ') + path("notes.txt")));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("zip"));
        QVERIFY(command->toPlainText().contains(QStringLiteral("-tzip")));
        // The password is asked by 7-Zip, never written out.
        child<QLineEdit>(dialog, "password")->setText(QStringLiteral("secret"));
        QVERIFY(command->toPlainText().contains(QStringLiteral(" -p ")));
        QVERIFY(!command->toPlainText().contains(QStringLiteral("secret")));
    }

    void savesTheCommandAsAScript()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        dialog.setProgram(QStringLiteral("/usr/bin/7z"));
        const QString script = path("job.sh");
        QVERIFY(dialog.saveScript(script));
        QFile file(script);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(file.readAll());
        QVERIFY(text.startsWith(QStringLiteral("#!/bin/sh\n")));
        QVERIFY(text.contains(child<QPlainTextEdit>(dialog, "command")->toPlainText()));
        QVERIFY(file.permissions() & QFileDevice::ExeOwner);
        QCOMPARE(app::CreateArchiveDialog::scriptFolder(),
                 QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                     + QStringLiteral("/CeaZip/Scripts"));
        // The script guards the archive it makes.
        QVERIFY(text.contains(QStringLiteral("[ -e ")));
    }

    void noScriptOfInvalidChoices()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QLineEdit>(dialog, "folder")->setText(QStringLiteral("relative"));
        QVERIFY(!dialog.saveScript(path("bad.sh")));
        QVERIFY(!QFile::exists(path("bad.sh")));
    }

    // 7z would ask for the password alone, without the keyfile's hash: no
    // script. PEA's script names the keyfile.
    void noScriptWithAKeyfileOutsidePea()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        child<QLineEdit>(dialog, "keyfile")->setText(path("b.txt"));
        QVERIFY(!dialog.saveScript(path("keyed.sh")));
        QVERIFY(!QFile::exists(path("keyed.sh")));
        child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("pea"));
        child<QLineEdit>(dialog, "password")->setText(QStringLiteral("pw"));
        child<QLineEdit>(dialog, "confirmPassword")->setText(QStringLiteral("pw"));
        QVERIFY(dialog.saveScript(path("keyed.sh")));
    }

    void presetOnInputsItsTypeCannotTake()
    {
        {
            app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
            child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("gzip"));
            dialog.savePreset(QStringLiteral("Gz"));
        }
        app::CreateArchiveDialog dialog({path("notes.txt"), path("b.txt")}, *m_settings);
        pick(dialog, QStringLiteral("Gz"));
        QCOMPARE(child<QComboBox>(dialog, "type")->currentText(), QStringLiteral("7z"));
        QCOMPARE(dialog.problem(), QString());
    }

    void presetNames()
    {
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        dialog.savePreset(QStringLiteral("Quick CD"));
        dialog.savePreset(QStringLiteral("quick cd")); // The same, by case.
        QCOMPARE(m_settings->createPresets().size(), 1);
        dialog.savePreset(QStringLiteral("No preset")); // The box's own row.
        dialog.savePreset(QStringLiteral("   "));
        QCOMPARE(m_settings->createPresets().size(), 1);
    }

    void presets()
    {
        {
            app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
            child<QComboBox>(dialog, "type")->setCurrentText(QStringLiteral("zip"));
            child<QComboBox>(dialog, "level")->setCurrentText(QStringLiteral("Fastest"));
            child<QComboBox>(dialog, "split")->setCurrentText(QStringLiteral("CD 700 MB"));
            dialog.savePreset(QStringLiteral("Quick CD"));
            QCOMPARE(m_settings->createPresets().size(), 1);
        }
        app::CreateArchiveDialog dialog({path("notes.txt")}, *m_settings);
        auto *preset = child<QComboBox>(dialog, "preset");
        QCOMPARE(preset->count(), 2); // "No preset" and the one saved.
        QCOMPARE(child<QComboBox>(dialog, "split")->currentIndex(), 0);
        pick(dialog, QStringLiteral("Quick CD"));
        QCOMPARE(child<QComboBox>(dialog, "type")->currentText(), QStringLiteral("zip"));
        QCOMPARE(child<QComboBox>(dialog, "level")->currentText(), QStringLiteral("Fastest"));
        QCOMPARE(dialog.options().volumeSize, 700LL * 1024 * 1024);
        // Picking it again, once shown, goes back to it.
        child<QComboBox>(dialog, "level")->setCurrentText(QStringLiteral("Normal"));
        pick(dialog, QStringLiteral("Quick CD"));
        QCOMPARE(child<QComboBox>(dialog, "level")->currentText(), QStringLiteral("Fastest"));
        // Saving under the same name replaces it.
        child<QComboBox>(dialog, "level")->setCurrentText(QStringLiteral("Ultra"));
        dialog.savePreset(QStringLiteral("Quick CD"));
        QCOMPARE(m_settings->createPresets().size(), 1);
        QCOMPARE(m_settings->createPresets().first().options.level, CompressionLevel::Ultra);
        dialog.deletePreset(QStringLiteral("Quick CD"));
        QVERIFY(m_settings->createPresets().isEmpty());
        QCOMPARE(preset->count(), 1);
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

    // As choosing it in the box does, even when it is shown already.
    static void pick(const QWidget &dialog, const QString &name)
    {
        auto *preset = child<QComboBox>(dialog, "preset");
        const int index = preset->findText(name);
        QVERIFY(index > 0);
        preset->setCurrentIndex(index);
        emit preset->activated(index);
    }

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
