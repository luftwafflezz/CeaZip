// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: reading PeaZip's conf.txt
//
// Translated to C++/Qt 6 from PeaZip's peach.pas and list_utils.pas
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "core/PeaZipConf.h"

#include "core/PeaZipConfSchema.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <optional>

namespace ceazip::core {

namespace {

QString latin1(std::string_view text)
{
    return QString::fromLatin1(text.data(), qsizetype(text.size()));
}

// Lines of a text file, as Pascal's readln returns them: without the line
// break, and with no extra empty line after a final line break.
class LineReader
{
public:
    explicit LineReader(QStringView text)
    {
        // read_header() in list_utils.pas: an optional UTF-8 BOM.
        if (text.startsWith(QChar(0xFEFF)))
            text = text.mid(1);
        if (text.endsWith(QLatin1Char('\n')))
            text.chop(1);
        if (!text.isEmpty())
            m_lines = text.split(QLatin1Char('\n'));
    }

    std::optional<QStringView> next()
    {
        if (m_next >= m_lines.size())
            return std::nullopt;
        QStringView line = m_lines.at(m_next++);
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        return line;
    }

private:
    QList<QStringView> m_lines;
    qsizetype m_next = 0;
};

} // namespace

PeaZipConfData parsePeaZipConf(QStringView text)
{
    PeaZipConfData data;
    LineReader reader(text);
    data.stop = PeaZipConfData::Stop::EndOfFile;

    // readconf_file: the theme path, then readconf_colors.
    for (std::string_view name : peazipConfThemeNames()) {
        const std::optional<QStringView> line = reader.next();
        if (!line)
            return data;
        data.values.insert(latin1(name), line->toString());
    }

    // readconf_file reads [language] and the language file;
    // readconf_defaults reads each later group as a blank line, the label
    // and the values.
    for (const PeaZipConfGroup &group : peazipConfGroups()) {
        if (group.blankBefore && !reader.next())
            return data;
        const std::optional<QStringView> label = reader.next();
        if (!label)
            return data;
        if (*label != latin1(group.label)) {
            data.stop = PeaZipConfData::Stop::LabelMismatch;
            data.expectedLabel = latin1(group.label);
            data.foundLabel = label->toString();
            return data;
        }
        QHash<QString, QString> values;
        for (std::string_view name : group.names) {
            const std::optional<QStringView> line = reader.next();
            if (!line)
                return data;
            values.insert(latin1(name), line->toString());
        }
        data.values.insert(values);
        ++data.groupsRead;
    }
    data.stop = PeaZipConfData::Stop::EndOfLayout;
    return data;
}

PeaZipConfData readPeaZipConf(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return PeaZipConfData();
    return parsePeaZipConf(QString::fromUtf8(file.readAll()));
}

QString findPeaZipConf()
{
    // conf_checktype() in load_conf.
    const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString folder = xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config/peazip")
                                         : xdg + QStringLiteral("/peazip");
    const QString path = QDir(folder).filePath(QStringLiteral("conf.txt"));
    return QFileInfo(path).isFile() ? path : QString();
}

} // namespace ceazip::core
