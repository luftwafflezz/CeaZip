// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Create archive dialog
//
// Translated to C++/Qt 6 from PeaZip's peach.pas (the add panel)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// Changed: written for Qt as a dialog, with the options of 7-Zip only.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at your
// option) any later version. See LICENSE and NOTICE for details.

#include "CreateArchiveDialog.h"
#include "TextSafety.h"

#include "core/CommandScript.h"
#include "pea/PeaWriter.h"
#include "core/Settings.h"
#include "core/backends/StreamCommand.h"
#include "core/backends/ZpaqCommand.h"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

using core::ArchiveType;
using core::CompressionLevel;

// In the order shown.
constexpr ArchiveType kTypes[] = {ArchiveType::SevenZip, ArchiveType::Zip,   ArchiveType::Tar,
                                  ArchiveType::Gzip,     ArchiveType::Bzip2, ArchiveType::Xz,
                                  ArchiveType::Wim,      ArchiveType::Pea,   ArchiveType::Zstd,
                                  ArchiveType::Brotli,   ArchiveType::Zpaq,  ArchiveType::Upx};
constexpr CompressionLevel kLevels[] = {CompressionLevel::Store,   CompressionLevel::Fastest,
                                        CompressionLevel::Fast,    CompressionLevel::Normal,
                                        CompressionLevel::Maximum, CompressionLevel::Ultra};

QString typeName(ArchiveType type)
{
    switch (type) {
    case ArchiveType::SevenZip:
        return QStringLiteral("7z");
    case ArchiveType::Zip:
        return QStringLiteral("zip");
    case ArchiveType::Tar:
        return QStringLiteral("tar");
    case ArchiveType::Gzip:
        return QStringLiteral("gzip");
    case ArchiveType::Bzip2:
        return QStringLiteral("bzip2");
    case ArchiveType::Xz:
        return QStringLiteral("xz");
    case ArchiveType::Wim:
        return QStringLiteral("wim");
    case ArchiveType::Zstd:
        return QStringLiteral("zstd");
    case ArchiveType::Brotli:
        return QStringLiteral("brotli");
    case ArchiveType::Zpaq:
        return QStringLiteral("zpaq");
    case ArchiveType::Upx:
        return QStringLiteral("upx");
    case ArchiveType::Pea:
        return QStringLiteral("pea");
    }
    return QString();
}

bool isFolder(const QString &path)
{
    return QFileInfo(path).isDir();
}

// Rows of the split box before the presets.
constexpr int kNoSplit = 0;
constexpr int kCustomSplit = 1;

} // namespace

CreateArchiveDialog::CreateArchiveDialog(const QStringList &inputs, core::Settings &settings,
                                         QWidget *parent)
    : QDialog(parent), m_inputs(inputs), m_settings(settings)
{
    // PeaZip's texts where it has them.
    setWindowTitle(tr("Create new archive"));

    auto *items = new QListWidget(this);
    items->setObjectName(QStringLiteral("inputs"));
    for (const QString &input : inputs) {
        auto *item = new QListWidgetItem(QFileInfo(input).fileName(), items);
        item->setToolTip(plainTip(input));
    }
    items->setMaximumHeight(110);

    m_folder = new QLineEdit(this);
    m_folder->setObjectName(QStringLiteral("folder"));
    if (!inputs.isEmpty())
        m_folder->setText(QFileInfo(inputs.first()).absolutePath());
    auto *browse = new QPushButton(tr("Browse..."), this);
    connect(browse, &QPushButton::clicked, this, &CreateArchiveDialog::chooseFolder);
    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(m_folder);
    folderRow->addWidget(browse);

    m_name = new QLineEdit(this);
    m_name->setObjectName(QStringLiteral("name"));
    m_extension = new QLabel(this);
    m_extension->setTextFormat(Qt::PlainText); // It may show names.
    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(m_name);
    nameRow->addWidget(m_extension);

    m_type = new QComboBox(this);
    m_type->setObjectName(QStringLiteral("type"));
    for (ArchiveType type : kTypes)
        m_type->addItem(typeName(type), int(type));

    m_level = new QComboBox(this);
    m_level->setObjectName(QStringLiteral("level"));
    m_level->addItems({tr("Store"), tr("Fastest"), tr("Fast"), tr("Normal"), tr("Maximum"),
                       tr("Ultra")});
    m_method = new QComboBox(this);
    m_method->setObjectName(QStringLiteral("method"));
    m_solid = new QCheckBox(tr("Solid"), this);
    m_solid->setObjectName(QStringLiteral("solid"));
    m_solid->setChecked(true);
    m_tarBefore = new QCheckBox(tr("TAR before"), this);
    m_tarBefore->setObjectName(QStringLiteral("tarBefore"));
    m_tarBefore->setToolTip(tr("Archive data in TAR format before than in specified type."));
    m_longWindow = new QCheckBox(tr("Long window, 2 GB (--long=31)"), this);
    m_longWindow->setObjectName(QStringLiteral("longWindow"));
    m_longWindow->setToolTip(tr("Finds repeats up to 2 GB apart. Creating and extracting may take over 2 GB of "
                                "memory, and other programs may need zstd's --long=31 to extract."));

    m_password = new QLineEdit(this);
    m_password->setObjectName(QStringLiteral("password"));
    m_password->setEchoMode(QLineEdit::Password);
    m_confirmPassword = new QLineEdit(this);
    m_confirmPassword->setObjectName(QStringLiteral("confirmPassword"));
    m_confirmPassword->setEchoMode(QLineEdit::Password);
    m_keyfile = new QLineEdit(this);
    m_keyfile->setObjectName(QStringLiteral("keyfile"));
    m_keyfile->setPlaceholderText(tr("None"));
    m_keyfileButton = new QPushButton(tr("Browse..."), this);
    connect(m_keyfileButton, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(this, tr("Keyfile"), m_keyfile->text());
        if (!file.isEmpty())
            m_keyfile->setText(file);
    });
    auto *keyfileRow = new QHBoxLayout;
    keyfileRow->addWidget(m_keyfile, 1);
    keyfileRow->addWidget(m_keyfileButton);
    m_encryptNames = new QCheckBox(tr("Encrypt also file names (if supported by the format)"), this);
    m_encryptNames->setObjectName(QStringLiteral("encryptNames"));
    m_zipAes = new QCheckBox(tr("AES-256 encryption (else ZipCrypto, weaker but more compatible)"),
                             this);
    m_zipAes->setObjectName(QStringLiteral("zipAes"));
    m_zipAes->setChecked(false);

    m_split = new QComboBox(this);
    m_split->setObjectName(QStringLiteral("split"));
    m_split->addItem(tr("Single volume"));
    m_split->addItem(tr("Custom size"));
    for (const core::VolumePreset &preset : core::volumePresets())
        m_split->addItem(preset.name, preset.bytes);
    m_volumeSize = new QSpinBox(this);
    m_volumeSize->setObjectName(QStringLiteral("volumeSize"));
    m_volumeSize->setRange(1, 1 << 30);
    m_volumeSize->setValue(100);
    m_volumeUnit = new QComboBox(this);
    m_volumeUnit->setObjectName(QStringLiteral("volumeUnit"));
    m_volumeUnit->addItem(QStringLiteral("KB"), qint64(1024));
    m_volumeUnit->addItem(QStringLiteral("MB"), qint64(1024) * 1024);
    m_volumeUnit->addItem(QStringLiteral("GB"), qint64(1024) * 1024 * 1024);
    m_volumeUnit->setCurrentIndex(1); // MB
    auto *splitRow = new QHBoxLayout;
    splitRow->addWidget(m_split, 1);
    splitRow->addWidget(m_volumeSize);
    splitRow->addWidget(m_volumeUnit);

    m_problem = new QLabel(this);
    m_problem->setTextFormat(Qt::PlainText); // It may show names.
    m_problem->setObjectName(QStringLiteral("problem"));
    m_problem->setWordWrap(true);

    m_preset = new QComboBox(this);
    m_preset->setObjectName(QStringLiteral("preset"));
    auto *savePresetButton = new QPushButton(tr("Save preset..."), this);
    auto *deletePresetButton = new QPushButton(tr("Delete preset"), this);
    connect(savePresetButton, &QPushButton::clicked, this, &CreateArchiveDialog::askPresetName);
    connect(deletePresetButton, &QPushButton::clicked, this, [this]() {
        if (m_preset->currentIndex() > 0)
            deletePreset(m_preset->currentText());
    });
    auto *presetRow = new QHBoxLayout;
    presetRow->addWidget(m_preset, 1);
    presetRow->addWidget(savePresetButton);
    presetRow->addWidget(deletePresetButton);

    // PeaZip's console tab: the command the task will run.
    m_command = new QPlainTextEdit(this);
    m_command->setObjectName(QStringLiteral("command"));
    m_command->setReadOnly(true);
    m_command->setMaximumHeight(70);
    auto *scriptButton = new QPushButton(tr("Save as script..."), this);
    connect(scriptButton, &QPushButton::clicked, this, &CreateArchiveDialog::askScriptPath);

    auto *form = new QFormLayout;
    form->addRow(tr("Preset"), presetRow);
    form->addRow(tr("Add"), items);
    form->addRow(tr("Folder"), folderRow);
    form->addRow(tr("Name"), nameRow);
    form->addRow(tr("Type"), m_type);
    form->addRow(tr("Compression"), m_level);
    form->addRow(tr("Method"), m_method);
    form->addRow(QString(), m_solid);
    form->addRow(QString(), m_tarBefore);
    form->addRow(QString(), m_longWindow);
    form->addRow(tr("Password"), m_password);
    form->addRow(tr("Confirm password"), m_confirmPassword);
    form->addRow(tr("Keyfile"), keyfileRow);
    form->addRow(QString(), m_encryptNames);
    form->addRow(QString(), m_zipAes);
    form->addRow(tr("Split"), splitRow);
    form->addRow(tr("Command"), m_command);
    form->addRow(QString(), scriptButton);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Create"));
    connect(buttons, &QDialogButtonBox::accepted, this, &CreateArchiveDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &CreateArchiveDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    // The last choices; 7z when the last type cannot take these inputs.
    ArchiveType remembered = m_settings.createType();
    if (!takesInputs(remembered))
        remembered = ArchiveType::SevenZip;
    m_type->setCurrentIndex(m_type->findData(int(remembered)));
    m_level->setCurrentIndex(int(m_settings.createLevel()));
    onTypeChanged();
    const int method = m_method->findText(m_settings.createMethod());
    if (method >= 0)
        m_method->setCurrentIndex(method);

    showPresets(QString());
    // On every choice, also of the preset shown: it goes back to it.
    connect(m_preset, &QComboBox::activated, this, &CreateArchiveDialog::applyPreset);
    connect(m_type, &QComboBox::currentIndexChanged, this, &CreateArchiveDialog::onTypeChanged);
    connect(m_tarBefore, &QCheckBox::toggled, this, [this](bool on) {
        m_tarWanted = on;
        showName();
    });
    connect(m_split, &QComboBox::currentIndexChanged, this, &CreateArchiveDialog::updateEnabled);
    connect(m_password, &QLineEdit::textChanged, this, &CreateArchiveDialog::updateEnabled);
    connect(m_keyfile, &QLineEdit::textChanged, this, &CreateArchiveDialog::updateEnabled);

    // The command follows every choice.
    for (QLineEdit *edit : {m_folder, m_name, m_password, m_keyfile})
        connect(edit, &QLineEdit::textChanged, this, &CreateArchiveDialog::updateCommand);
    for (QComboBox *box : {m_type, m_level, m_method, m_split, m_volumeUnit})
        connect(box, &QComboBox::currentIndexChanged, this, &CreateArchiveDialog::updateCommand);
    for (QCheckBox *check : {m_solid, m_tarBefore, m_longWindow, m_encryptNames, m_zipAes})
        connect(check, &QCheckBox::toggled, this, &CreateArchiveDialog::updateCommand);
    connect(m_volumeSize, &QSpinBox::valueChanged, this, &CreateArchiveDialog::updateCommand);
    updateCommand();
}

core::ArchiveType CreateArchiveDialog::type() const
{
    return core::ArchiveType(m_type->currentData().toInt());
}

QString CreateArchiveDialog::defaultName() const
{
    return core::baseArchiveName(m_inputs, core::takesSingleFile(type()) && !tarBefore(), isFolder);
}

bool CreateArchiveDialog::needsTar() const
{
    return core::takesSingleFile(type()) && (m_inputs.size() != 1 || isFolder(m_inputs.first()));
}

bool CreateArchiveDialog::takesInputs(ArchiveType type) const
{
    return !core::takesSingleFile(type) || core::canTarBefore(type)
        || (m_inputs.size() == 1 && !isFolder(m_inputs.first()));
}

bool CreateArchiveDialog::tarBefore() const
{
    return core::canTarBefore(type()) && (m_tarWanted || needsTar());
}

void CreateArchiveDialog::showTarBefore()
{
    // As PeaZip, set by itself where the type takes one file only.
    const QSignalBlocker blocker(m_tarBefore);
    m_tarBefore->setChecked(tarBefore());
    m_tarBefore->setEnabled(core::canTarBefore(type()) && !needsTar());
}

void CreateArchiveDialog::showName()
{
    // The name follows the type (notes.txt.gz, notes.7z) until edited.
    if (m_name->text().isEmpty() || m_name->text() == m_shownDefault) {
        m_shownDefault = defaultName();
        m_name->setText(m_shownDefault);
    }
    m_extension->setText(core::archiveExtension(options()));
}

void CreateArchiveDialog::onTypeChanged()
{
    showTarBefore();
    showName();

    const QString current = m_method->currentText();
    m_method->clear();
    m_method->addItems(core::sevenZipMethods(type()));
    const int keep = m_method->findText(current);
    if (keep >= 0)
        m_method->setCurrentIndex(keep);
    updateEnabled();
}

void CreateArchiveDialog::updateEnabled()
{
    const ArchiveType t = type();
    m_level->setEnabled(t != ArchiveType::Tar && t != ArchiveType::Wim);
    m_method->setEnabled(m_method->count() > 0);
    m_solid->setEnabled(t == ArchiveType::SevenZip);
    m_longWindow->setEnabled(t == ArchiveType::Zstd);
    const bool encrypt = core::canEncrypt(t);
    // Left enabled with text, so a password the type cannot keep can be
    // cleared.
    m_password->setEnabled(encrypt || !m_password->text().isEmpty());
    m_confirmPassword->setEnabled(encrypt || !m_confirmPassword->text().isEmpty());
    m_keyfile->setEnabled(encrypt || !m_keyfile->text().isEmpty());
    m_keyfileButton->setEnabled(encrypt);
    m_encryptNames->setEnabled(t == ArchiveType::SevenZip);
    m_zipAes->setEnabled(t == ArchiveType::Zip);
    // zstd, brotli, zpaq and upx write no volumes.
    m_split->setEnabled(core::writesVolumes(t));
    const bool custom = m_split->isEnabled() && m_split->currentIndex() == kCustomSplit;
    m_volumeSize->setEnabled(custom);
    m_volumeUnit->setEnabled(custom);
}

QString CreateArchiveDialog::archivePath() const
{
    const core::SevenZipAddOptions chosen = options();
    QString stem = core::withoutArchiveExtension(m_name->text(), type());
    if (chosen.tarBefore)
        stem = core::withoutArchiveExtension(stem, ArchiveType::Tar);
    const QString name = m_folder->text() + QLatin1Char('/') + stem + core::archiveExtension(chosen);
    return core::uniqueArchivePath(QDir::cleanPath(name), chosen.volumeSize > 0,
                                   [](const QString &path) { return QFileInfo::exists(path); });
}

core::SevenZipAddOptions CreateArchiveDialog::options() const
{
    core::SevenZipAddOptions options;
    options.type = type();
    options.level = kLevels[qBound(0, m_level->currentIndex(), 5)];
    options.method = m_method->currentText();
    options.solid = m_solid->isChecked();
    options.tarBefore = tarBefore();
    options.longWindow = options.type == ArchiveType::Zstd && m_longWindow->isChecked();
    options.encrypt =
        core::canEncrypt(options.type) && !(m_password->text().isEmpty() && m_keyfile->text().isEmpty());
    if (options.encrypt && options.type == ArchiveType::Pea && !m_keyfile->text().isEmpty())
        options.keyfile = QFileInfo(m_keyfile->text()).absoluteFilePath();
    if (options.encrypt && options.type == ArchiveType::Pea) {
        // With a keyfile and no password, "default", as PeaZip.
        const QString password =
            m_password->text().isEmpty() && !options.keyfile.isEmpty() ? QStringLiteral("default") : m_password->text();
        // What ceazip-pea reads of the keyfile: its first 2048 bytes; all
        // of them from a pipe or device, whose size says 0.
        const QFileInfo keyfile(options.keyfile);
        const qint64 keyfileBytes = options.keyfile.isEmpty() ? 0 : keyfile.isFile() ? keyfile.size() : 2048;
        options.peaCascade = pea::peaCascadeFits(password.toUtf8().size(), keyfileBytes);
    }
    options.encryptNames = m_encryptNames->isChecked();
    options.zipAes = m_zipAes->isChecked();
    // Options > Filters, for what 7-Zip writes (the tar too).
    if (core::sevenZipWrites(options.type) || options.tarBefore)
        options.filters = m_settings.filters();
    if (!core::writesVolumes(options.type))
        options.volumeSize = 0;
    else if (m_split->currentIndex() == kCustomSplit)
        options.volumeSize = m_volumeSize->value() * m_volumeUnit->currentData().toLongLong();
    else if (m_split->currentIndex() > kCustomSplit)
        options.volumeSize = m_split->currentData().toLongLong();
    return options;
}

std::optional<core::Secret> CreateArchiveDialog::secret() const
{
    if (!core::canEncrypt(type()))
        return core::Secret{};
    return core::makeSecret(m_password->text(), m_keyfile->text());
}

QString CreateArchiveDialog::problem() const
{
    const QString name = m_name->text();
    if (name.trimmed().isEmpty())
        return tr("Enter a name for the archive.");
    if (name.contains(QLatin1Char('/')))
        return tr("The name cannot contain \"/\".");
    // The folder itself, or the one above it.
    if (name == QStringLiteral(".") || name == QStringLiteral(".."))
        return tr("The name cannot be \"%1\".").arg(name);
    const QFileInfo folder(m_folder->text());
    if (!folder.isAbsolute() || !folder.isDir())
        return tr("%1 is not a folder.").arg(m_folder->text());
    if (!folder.isWritable())
        return tr("%1 cannot be written to.").arg(m_folder->text());
    if (!takesInputs(type()))
        return tr("The %1 type compresses a single file; choose 7z, zip or tar for several items.")
            .arg(typeName(type()));
    if (!core::canEncrypt(type()) && !m_password->text().isEmpty())
        return tr("The %1 type cannot keep a password: choose 7z, zip or pea, or clear the password.")
            .arg(typeName(type()));
    if (!core::canEncrypt(type()) && !m_keyfile->text().isEmpty())
        return tr("The %1 type cannot use a keyfile: choose 7z, zip or pea, or clear the keyfile.")
            .arg(typeName(type()));
    const QString password = core::canEncrypt(type()) ? m_password->text() : QString();
    if (password != (core::canEncrypt(type()) ? m_confirmPassword->text() : QString()))
        return tr("The passwords do not match.");
    const QFileInfo keyfile(m_keyfile->text());
    if (!m_keyfile->text().isEmpty() && (!keyfile.isFile() || !keyfile.isReadable()))
        return tr("The keyfile %1 cannot be read.").arg(m_keyfile->text());
    if (type() == ArchiveType::SevenZip && m_encryptNames->isChecked() && password.isEmpty()
        && m_keyfile->text().isEmpty())
        return tr("Enter a password or a keyfile to encrypt the file names.");
    // With exclusions, 7-Zip reads the inputs' paths as patterns.
    if (!core::sevenZipFilterSwitches(options().filters, false).isEmpty()) {
        const auto wild = std::find_if(m_inputs.cbegin(), m_inputs.cend(), core::hasWildcards);
        if (wild != m_inputs.cend())
            return tr("%1 has \"*\" or \"?\" in its path, which the advanced filters would read as a pattern: "
                      "turn the filters off (Options menu) to add it.")
                .arg(QDir::toNativeSeparators(*wild));
    }
    if (type() == ArchiveType::Zpaq && !tarBefore()) {
        const QStringList repeated = core::zpaqRepeatedInputs(m_inputs);
        if (!repeated.isEmpty())
            return tr("zpaq would store %1 once, under another selected name: leave it out.")
                .arg(QFileInfo(repeated.first()).fileName());
    }
    if (type() == ArchiveType::Zpaq && core::zpaqNameProblem(archivePath()))
        return tr("zpaq reads \"*\" and \"?\" in an archive's name as parts: choose another name.");
    return QString();
}

void CreateArchiveDialog::accept()
{
    const QString why = problem();
    m_problem->setText(why);
    if (!why.isEmpty())
        return;
    m_settings.setCreateType(type());
    m_settings.setCreateLevel(kLevels[qBound(0, m_level->currentIndex(), 5)]);
    if (m_method->isEnabled())
        m_settings.setCreateMethod(m_method->currentText());
    m_settings.sync();
    QDialog::accept();
}

void CreateArchiveDialog::setProgram(const QString &program)
{
    m_program = program;
    updateCommand();
}

void CreateArchiveDialog::updateCommand()
{
    if (!m_command)
        return;
    const QString archive = archivePath();
    if (tarBefore()) {
        const core::CreateStages stages = core::createArchiveStages(options());
        const QString tar = core::tarPlaceholder(tarFolder(archive), core::innerTarName(archive, type()));
        const core::CreateCommand command =
            core::createArchiveCommand(m_program, archive, {tar}, stages.archiveOptions);
        m_command->setPlainText(
            core::commandLine(m_program, core::sevenZipAddArguments(tar, m_inputs, stages.tarOptions))
            + QLatin1Char('\n') + core::commandLine(command.program, command.arguments));
        return;
    }
    const core::CreateCommand command = core::createArchiveCommand(m_program, archive, m_inputs, options());
    m_command->setPlainText(core::commandLine(command.program, command.arguments));
}

QStringList CreateArchiveDialog::otherTarFolders()
{
    return {QStandardPaths::writableLocation(QStandardPaths::CacheLocation), QDir::tempPath()};
}

QString CreateArchiveDialog::tarFolder(const QString &archive) const
{
    return core::tarBeforeFolder(archive, m_inputs, otherTarFolders());
}

bool CreateArchiveDialog::saveScript(const QString &path) const
{
    // A script of choices the dialog refuses would fail, or write
    // somewhere else than shown.
    if (!scriptProblem().isEmpty())
        return false;
    // Run again, 7-Zip would add to the archive the first run made: the
    // script stops instead.
    const QString archive = archivePath();
    QStringList guarded{archive};
    if (options().volumeSize > 0)
        guarded << archive + QStringLiteral(".001");
    QByteArray script;
    if (tarBefore()) {
        const core::CreateStages stages = core::createArchiveStages(options());
        const QString folder = tarFolder(archive);
        const QString name = core::innerTarName(archive, type());
        const QString tar = core::tarPlaceholder(folder, name);
        const core::CreateCommand command =
            core::createArchiveCommand(m_program, archive, {tar}, stages.archiveOptions);
        script = core::tarBeforeScript(m_program, core::sevenZipAddArguments(tar, m_inputs, stages.tarOptions),
                                       command.program, command.arguments, folder, name, guarded)
                     .toUtf8();
    } else {
        const core::CreateCommand command =
            core::createArchiveCommand(m_program, archive, m_inputs, options());
        script = core::commandScript(command.program, command.arguments, guarded).toUtf8();
    }
    // Whole or not at all: never a cut-off script.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(script) != script.size())
        return false;
    if (!file.commit())
        return false;
    return QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner
                                           | QFileDevice::ExeUser);
}

QString CreateArchiveDialog::scriptProblem() const
{
    if (!problem().isEmpty())
        return problem();
    // 7-Zip asks for the password when the script runs, and would not
    // put the keyfile's hash before it.
    if (type() != ArchiveType::Pea && core::canEncrypt(type()) && !m_keyfile->text().isEmpty())
        return tr("A script cannot use a keyfile with the %1 type.").arg(typeName(type()));
    return QString();
}

QString CreateArchiveDialog::scriptFolder()
{
    // Beside the language files (~/.local/share/CeaZip).
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/CeaZip/Scripts");
}

void CreateArchiveDialog::askScriptPath()
{
    QDir().mkpath(scriptFolder());
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save as script"), scriptFolder() + QLatin1Char('/') + m_name->text()
            + QStringLiteral(".sh"),
        tr("Shell scripts (*.sh)"));
    if (path.isEmpty())
        return;
    if (!scriptProblem().isEmpty())
        m_problem->setText(scriptProblem());
    else if (!saveScript(path))
        m_problem->setText(tr("%1 could not be written.").arg(path));
}

void CreateArchiveDialog::savePreset(const QString &name)
{
    // Not empty, and not the box's own first row.
    if (name.trimmed().isEmpty()
        || name.trimmed().compare(m_preset->itemText(0), Qt::CaseInsensitive) == 0)
        return;
    QList<core::CreatePreset> presets = m_settings.createPresets();
    core::CreatePreset preset{name.trimmed(), options()};
    preset.options.encrypt = false; // Never a password.
    bool replaced = false;
    for (core::CreatePreset &existing : presets) {
        if (existing.name.compare(preset.name, Qt::CaseInsensitive) == 0) {
            existing = preset;
            replaced = true;
        }
    }
    if (!replaced)
        presets << preset;
    m_settings.setCreatePresets(presets);
    m_settings.sync();
    showPresets(preset.name);
}

void CreateArchiveDialog::deletePreset(const QString &name)
{
    QList<core::CreatePreset> presets = m_settings.createPresets();
    presets.removeIf([&name](const core::CreatePreset &preset) { return preset.name == name; });
    m_settings.setCreatePresets(presets);
    m_settings.sync();
    showPresets(QString());
}

void CreateArchiveDialog::askPresetName()
{
    bool ok = false;
    const QString current = m_preset->currentIndex() > 0 ? m_preset->currentText() : QString();
    const QString name = QInputDialog::getText(this, tr("Save preset"), tr("Name of the preset:"),
                                               QLineEdit::Normal, current, &ok);
    if (ok)
        savePreset(name);
}

void CreateArchiveDialog::showPresets(const QString &current)
{
    const QSignalBlocker blocker(m_preset);
    m_preset->clear();
    m_preset->addItem(tr("No preset"));
    for (const core::CreatePreset &preset : m_settings.createPresets())
        m_preset->addItem(preset.name);
    m_preset->setCurrentIndex(qMax(0, m_preset->findText(current)));
}

void CreateArchiveDialog::applyPreset(int index)
{
    if (index <= 0)
        return;
    const QString name = m_preset->itemText(index);
    for (const core::CreatePreset &preset : m_settings.createPresets()) {
        if (preset.name == name)
            setOptions(preset.options);
    }
}

void CreateArchiveDialog::setOptions(const core::SevenZipAddOptions &options)
{
    // As at start: 7z when the type cannot take these inputs.
    ArchiveType type = options.type;
    if (!takesInputs(type))
        type = ArchiveType::SevenZip;
    m_tarWanted = options.tarBefore;
    m_type->setCurrentIndex(m_type->findData(int(type)));
    onTypeChanged();
    m_level->setCurrentIndex(int(options.level));
    const int method = m_method->findText(options.method);
    if (method >= 0)
        m_method->setCurrentIndex(method);
    m_solid->setChecked(options.solid);
    m_longWindow->setChecked(options.longWindow);
    m_encryptNames->setChecked(options.encryptNames);
    m_zipAes->setChecked(options.zipAes);
    if (options.volumeSize <= 0) {
        m_split->setCurrentIndex(kNoSplit);
    } else if (const int preset = m_split->findData(options.volumeSize); preset > kCustomSplit) {
        m_split->setCurrentIndex(preset);
    } else {
        m_split->setCurrentIndex(kCustomSplit);
        // The largest unit the size is a whole number of.
        for (int unit = m_volumeUnit->count() - 1; unit >= 0; --unit) {
            const qint64 bytes = m_volumeUnit->itemData(unit).toLongLong();
            if (options.volumeSize % bytes == 0 || unit == 0) {
                m_volumeUnit->setCurrentIndex(unit);
                m_volumeSize->setValue(int(qMax<qint64>(1, options.volumeSize / bytes)));
                break;
            }
        }
    }
    updateEnabled();
    updateCommand();
}

void CreateArchiveDialog::chooseFolder()
{
    const QString folder =
        QFileDialog::getExistingDirectory(this, tr("Folder"), m_folder->text());
    if (!folder.isEmpty())
        m_folder->setText(folder);
}

} // namespace ceazip::app
