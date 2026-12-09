// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Create archive dialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// After PeaZip's add panel (peach.pas, by Giorgio Tani,
// https://github.com/peazip/PeaZip, revision a0fcc32; LGPL-3.0-or-later).
// Changed: written for Qt as a dialog, with the options of 7-Zip only.

#include "CreateArchiveDialog.h"

#include "core/Settings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace ceazip::app {

namespace {

using core::ArchiveType;
using core::CompressionLevel;

// In the order shown.
constexpr ArchiveType kTypes[] = {ArchiveType::SevenZip, ArchiveType::Zip,   ArchiveType::Tar,
                                  ArchiveType::Gzip,     ArchiveType::Bzip2, ArchiveType::Xz,
                                  ArchiveType::Wim};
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
        item->setToolTip(input);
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

    m_password = new QLineEdit(this);
    m_password->setObjectName(QStringLiteral("password"));
    m_password->setEchoMode(QLineEdit::Password);
    m_confirmPassword = new QLineEdit(this);
    m_confirmPassword->setObjectName(QStringLiteral("confirmPassword"));
    m_confirmPassword->setEchoMode(QLineEdit::Password);
    m_encryptNames = new QCheckBox(tr("Encrypt also file names (if supported by the format)"), this);
    m_encryptNames->setObjectName(QStringLiteral("encryptNames"));
    m_zipAes = new QCheckBox(tr("AES-256 encryption (else ZipCrypto, weaker but more compatible)"),
                             this);
    m_zipAes->setObjectName(QStringLiteral("zipAes"));
    m_zipAes->setChecked(true);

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
    m_problem->setObjectName(QStringLiteral("problem"));
    m_problem->setWordWrap(true);

    auto *form = new QFormLayout;
    form->addRow(tr("Add"), items);
    form->addRow(tr("Folder"), folderRow);
    form->addRow(tr("Name"), nameRow);
    form->addRow(tr("Type"), m_type);
    form->addRow(tr("Compression"), m_level);
    form->addRow(tr("Method"), m_method);
    form->addRow(QString(), m_solid);
    form->addRow(tr("Password"), m_password);
    form->addRow(tr("Confirm password"), m_confirmPassword);
    form->addRow(QString(), m_encryptNames);
    form->addRow(QString(), m_zipAes);
    form->addRow(tr("Split"), splitRow);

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
    if (core::takesSingleFile(remembered) && (inputs.size() != 1 || isFolder(inputs.first())))
        remembered = ArchiveType::SevenZip;
    m_type->setCurrentIndex(m_type->findData(int(remembered)));
    m_level->setCurrentIndex(int(m_settings.createLevel()));
    onTypeChanged();
    const int method = m_method->findText(m_settings.createMethod());
    if (method >= 0)
        m_method->setCurrentIndex(method);

    connect(m_type, &QComboBox::currentIndexChanged, this, &CreateArchiveDialog::onTypeChanged);
    connect(m_split, &QComboBox::currentIndexChanged, this, &CreateArchiveDialog::updateEnabled);
    connect(m_password, &QLineEdit::textChanged, this, &CreateArchiveDialog::updateEnabled);
}

core::ArchiveType CreateArchiveDialog::type() const
{
    return core::ArchiveType(m_type->currentData().toInt());
}

QString CreateArchiveDialog::defaultName() const
{
    return core::baseArchiveName(m_inputs, core::takesSingleFile(type()), isFolder);
}

void CreateArchiveDialog::onTypeChanged()
{
    // The name follows the type (notes.txt.gz, notes.7z) until edited.
    if (m_name->text().isEmpty() || m_name->text() == m_shownDefault) {
        m_shownDefault = defaultName();
        m_name->setText(m_shownDefault);
    }
    m_extension->setText(core::archiveExtension(type()));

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
    const bool encrypt = core::canEncrypt(t);
    // Left enabled with text, so a password the type cannot keep can be
    // cleared.
    m_password->setEnabled(encrypt || !m_password->text().isEmpty());
    m_confirmPassword->setEnabled(encrypt || !m_confirmPassword->text().isEmpty());
    m_encryptNames->setEnabled(t == ArchiveType::SevenZip);
    m_zipAes->setEnabled(t == ArchiveType::Zip);
    const bool custom = m_split->currentIndex() == kCustomSplit;
    m_volumeSize->setEnabled(custom);
    m_volumeUnit->setEnabled(custom);
}

QString CreateArchiveDialog::archivePath() const
{
    const QString name = m_folder->text() + QLatin1Char('/')
        + core::withoutArchiveExtension(m_name->text(), type()) + core::archiveExtension(type());
    return core::uniqueArchivePath(QDir::cleanPath(name), m_split->currentIndex() != kNoSplit,
                                   [](const QString &path) { return QFileInfo::exists(path); });
}

core::SevenZipAddOptions CreateArchiveDialog::options() const
{
    core::SevenZipAddOptions options;
    options.type = type();
    options.level = kLevels[qBound(0, m_level->currentIndex(), 5)];
    options.method = m_method->currentText();
    options.solid = m_solid->isChecked();
    options.encrypt = core::canEncrypt(options.type) && !m_password->text().isEmpty();
    options.encryptNames = m_encryptNames->isChecked();
    options.zipAes = m_zipAes->isChecked();
    if (m_split->currentIndex() == kCustomSplit)
        options.volumeSize = m_volumeSize->value() * m_volumeUnit->currentData().toLongLong();
    else if (m_split->currentIndex() > kCustomSplit)
        options.volumeSize = m_split->currentData().toLongLong();
    return options;
}

QString CreateArchiveDialog::password() const
{
    return core::canEncrypt(type()) ? m_password->text() : QString();
}

QString CreateArchiveDialog::problem() const
{
    const QString name = m_name->text();
    if (name.trimmed().isEmpty())
        return tr("Enter a name for the archive.");
    if (name.contains(QLatin1Char('/')))
        return tr("The name cannot contain \"/\".");
    const QFileInfo folder(m_folder->text());
    if (!folder.isAbsolute() || !folder.isDir())
        return tr("%1 is not a folder.").arg(m_folder->text());
    if (!folder.isWritable())
        return tr("%1 cannot be written to.").arg(m_folder->text());
    if (core::takesSingleFile(type()) && (m_inputs.size() != 1 || isFolder(m_inputs.first())))
        return tr("The %1 type compresses a single file; choose 7z, zip or tar for several items.")
            .arg(typeName(type()));
    if (!core::canEncrypt(type()) && !m_password->text().isEmpty())
        return tr("The %1 type cannot keep a password: choose 7z or zip, or clear the password.")
            .arg(typeName(type()));
    if (password() != (core::canEncrypt(type()) ? m_confirmPassword->text() : QString()))
        return tr("The passwords do not match.");
    if (type() == ArchiveType::SevenZip && m_encryptNames->isChecked() && password().isEmpty())
        return tr("Enter a password to encrypt the file names.");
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

void CreateArchiveDialog::chooseFolder()
{
    const QString folder =
        QFileDialog::getExistingDirectory(this, tr("Folder"), m_folder->text());
    if (!folder.isEmpty())
        m_folder->setText(folder);
}

} // namespace ceazip::app
