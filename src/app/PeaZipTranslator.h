// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: Qt translator over PeaZip's language files
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QTranslator>

#include <memory>
#include <utility>

namespace ceazip::core {
struct LanguageFile;
}

namespace ceazip::app {

// Translates CeaZip's tr() texts with a PeaZip language file. Each English
// text is looked up among PeaZip's English texts; the language file's text
// for the same key is the translation. Texts PeaZip does not have, or the
// language file does not translate, get no translation, so Qt shows the
// English.
//
// When the text is not found as it is, it is looked up again without "&"
// mnemonics and without a trailing "..." or ":", which are put back on the
// translation ("&Open..." finds PeaZip's "Open").
class PeaZipTranslator : public QTranslator
{
    Q_OBJECT

public:
    // english: ("group/key", English text) pairs in order of preference;
    // when two keys have the same English, the first one the language
    // translates is used. translated: texts by "group/key", as in
    // core::LanguageFile::texts.
    PeaZipTranslator(const QList<std::pair<QString, QString>> &english,
                     const QHash<QString, QString> &translated, QObject *parent = nullptr);

    // A translator from PeaZip's built-in English (core::defaultTexts())
    // and a language file.
    static std::unique_ptr<PeaZipTranslator> fromLanguageFile(const core::LanguageFile &file,
                                                              QObject *parent = nullptr);

    QString translate(const char *context, const char *sourceText,
                      const char *disambiguation = nullptr, int n = -1) const override;
    bool isEmpty() const override;

private:
    QHash<QString, QString> m_exact;      // English -> translation.
    QHash<QString, QString> m_normalized; // Bare English -> bare translation.
};

} // namespace ceazip::app
