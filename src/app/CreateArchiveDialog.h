// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the Create archive dialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// After PeaZip's add panel (peach.pas, by Giorgio Tani,
// https://github.com/peazip/PeaZip, revision a0fcc32; LGPL-3.0-or-later).
// Changed: written for Qt as a dialog, with the options of 7-Zip only.

#pragma once

#include "core/Secret.h"
#include "core/backends/SevenZipAddCommand.h"

#include <QDialog>
#include <QStringList>

#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QLineEdit;
class QSpinBox;

namespace ceazip::core {
class Settings;
}

namespace ceazip::app {

// Asks how to archive inputs (absolute paths on disk): where, of which
// type, how compressed, with which password, split or not. On accept, it
// remembers the type, level and method in settings.
class CreateArchiveDialog : public QDialog
{
    Q_OBJECT

public:
    CreateArchiveDialog(const QStringList &inputs, core::Settings &settings,
                        QWidget *parent = nullptr);

    QStringList inputs() const { return m_inputs; }
    // The archive to create: the folder and name chosen, with the type's
    // extension, made unique so an existing archive is never added to.
    QString archivePath() const;
    core::SevenZipAddOptions options() const;
    // The password and keyfile given (empty when the type cannot encrypt);
    // nullopt when the keyfile cannot be read.
    std::optional<core::Secret> secret() const;
    // Why the choices cannot be used, or nothing.
    QString problem() const;
    // Why they cannot be saved as a script, or nothing.
    QString scriptProblem() const;

    // The 7-Zip program shown in the command ("7z" until set).
    void setProgram(const QString &program);
    // Writes the command as an executable shell script; false on failure.
    bool saveScript(const QString &path) const;
    // Where scripts are offered to be saved (PeaZip's Scripts folder).
    static QString scriptFolder();
    // Saves the options shown as the preset name (replacing one of that
    // name), or deletes it.
    void savePreset(const QString &name);
    void deletePreset(const QString &name);

    void accept() override;

private:
    core::ArchiveType type() const;
    void onTypeChanged();
    void updateEnabled();
    QString defaultName() const;
    void chooseFolder();
    void updateCommand();
    void applyPreset(int index);
    void setOptions(const core::SevenZipAddOptions &options);
    void showPresets(const QString &current);
    void askPresetName();
    void askScriptPath();

    QStringList m_inputs;
    core::Settings &m_settings;
    QString m_shownDefault; // The name as filled in, until edited.
    QLineEdit *m_folder = nullptr;
    QLineEdit *m_name = nullptr;
    QLabel *m_extension = nullptr;
    QComboBox *m_type = nullptr;
    QComboBox *m_level = nullptr;
    QComboBox *m_method = nullptr;
    QCheckBox *m_solid = nullptr;
    QLineEdit *m_password = nullptr;
    QLineEdit *m_confirmPassword = nullptr;
    QLineEdit *m_keyfile = nullptr;
    QPushButton *m_keyfileButton = nullptr;
    QCheckBox *m_encryptNames = nullptr;
    QCheckBox *m_zipAes = nullptr;
    QComboBox *m_split = nullptr;
    QSpinBox *m_volumeSize = nullptr;
    QComboBox *m_volumeUnit = nullptr;
    QLabel *m_problem = nullptr;
    QComboBox *m_preset = nullptr;
    QPlainTextEdit *m_command = nullptr;
    QString m_program = QStringLiteral("7z");
};

} // namespace ceazip::app
