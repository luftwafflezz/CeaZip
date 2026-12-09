// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: Qt translator over PeaZip's language files
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "PeaZipTranslator.h"

#include "core/DefaultTexts.h"
#include "core/LanguageFile.h"

namespace ceazip::app {

namespace {

// A text without "&" mnemonics ("&&" stands for "&") and without a
// trailing "...", "…" or ":", which is returned separately.
struct BareText
{
    QString text;
    QString suffix;
};

BareText bare(const QString &text)
{
    BareText result;
    result.text.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == QLatin1Char('&')) {
            if (i + 1 < text.size() && text[i + 1] == QLatin1Char('&')) {
                result.text += QLatin1Char('&');
                ++i;
            }
            continue;
        }
        result.text += text[i];
    }
    for (const QString &suffix : {QStringLiteral("..."), QString(QChar(0x2026)), QStringLiteral(":")}) {
        if (result.text.endsWith(suffix)) {
            result.text.chop(suffix.size());
            result.suffix = suffix;
            break;
        }
    }
    return result;
}

} // namespace

PeaZipTranslator::PeaZipTranslator(const QList<std::pair<QString, QString>> &english,
                                   const QHash<QString, QString> &translated, QObject *parent)
    : QTranslator(parent)
{
    for (const auto &[key, text] : english) {
        const QString translation = translated.value(key);
        if (translation.isEmpty())
            continue;
        if (!m_exact.contains(text))
            m_exact.insert(text, translation);
        const QString bareEnglish = bare(text).text;
        if (!bareEnglish.isEmpty() && !m_normalized.contains(bareEnglish))
            m_normalized.insert(bareEnglish, bare(translation).text);
    }
}

std::unique_ptr<PeaZipTranslator> PeaZipTranslator::fromLanguageFile(const core::LanguageFile &file,
                                                                     QObject *parent)
{
    QList<std::pair<QString, QString>> english;
    const auto texts = core::defaultTexts();
    english.reserve(qsizetype(texts.size()));
    for (const core::DefaultText &text : texts) {
        english.emplace_back(
            QString::fromLatin1(text.group.data(), qsizetype(text.group.size())) + QLatin1Char('/')
                + QString::fromLatin1(text.key.data(), qsizetype(text.key.size())),
            QString::fromUtf8(text.english.data(), qsizetype(text.english.size())));
    }
    return std::make_unique<PeaZipTranslator>(english, file.texts, parent);
}

QString PeaZipTranslator::translate(const char *, const char *sourceText, const char *, int) const
{
    const QString source = QString::fromUtf8(sourceText);
    if (source.isEmpty())
        return QString();
    if (const auto exact = m_exact.constFind(source); exact != m_exact.cend())
        return *exact;
    const BareText bareSource = bare(source);
    if (bareSource.text.isEmpty())
        return QString();
    const QString translation = m_normalized.value(bareSource.text);
    return translation.isEmpty() ? QString() : translation + bareSource.suffix;
}

bool PeaZipTranslator::isEmpty() const
{
    return m_exact.isEmpty();
}

} // namespace ceazip::app
