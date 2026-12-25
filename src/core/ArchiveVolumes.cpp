// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the files a split archive is made of
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ArchiveVolumes.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <functional>

namespace ceazip::core {

namespace {

// name(0), name(1)... while they are on disk.
QStringList existing(const std::function<QString(int)> &name)
{
    QStringList files;
    for (int n = 0; QFileInfo(name(n)).isFile(); ++n)
        files << name(n);
    return files;
}

QString padded(int number, qsizetype width)
{
    return QString::number(number).rightJustified(width, QLatin1Char('0'));
}

} // namespace

QStringList archiveVolumes(const QString &path)
{
    QStringList files;

    // Numbered from 1, all alike.
    static const QRegularExpression numbered(
        QStringLiteral("^(.*\\.)(\\d{3,})$|^(.*\\.part)(\\d+)(\\.rar)$|^(.*\\.)(\\d{6})(\\.pea)$"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    // One main file, the others lettered: .rar, .r00 to .r99, .s00...;
    // .zip, .z01 to .z99, .z100...
    static const QRegularExpression lettered(
        QStringLiteral("^(.*\\.)(?:(rar)|(zip)|([r-y])\\d\\d|(z)\\d\\d+)$"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);

    if (const QRegularExpressionMatch match = numbered.match(path); match.hasMatch()) {
        const int group = match.hasCaptured(1) ? 1 : match.hasCaptured(3) ? 3 : 6;
        const QString before = match.captured(group);
        const qsizetype width = match.captured(group + 1).size();
        const QString after = group == 1 ? QString() : match.captured(group + 2);
        files = existing([&](int n) { return before + padded(n + 1, width) + after; });
    } else if (const QRegularExpressionMatch split = lettered.match(path); split.hasMatch()) {
        const QString base = split.captured(1);
        const QString extension = path.mid(base.size());
        const bool zip = split.hasCaptured(3) || split.hasCaptured(5);
        const bool upper = extension.at(0).isUpper();
        auto spelled = [upper](const QString &text) { return upper ? text.toUpper() : text; };
        // The main file may be the one given, however it is spelled.
        const bool isMain = split.hasCaptured(2) || split.hasCaptured(3);
        const QString main = isMain ? path : base + spelled(zip ? QStringLiteral("zip") : QStringLiteral("rar"));
        if (QFileInfo(main).isFile()) {
            files << main;
            files << existing([&](int n) {
                if (zip)
                    return base + spelled(QStringLiteral("z")) + padded(n + 1, 2);
                // .r99 is followed by .s00; past .z99 there is nothing.
                const QChar letter(ushort('r' + n / 100));
                return n < 900 ? base + spelled(QString(letter)) + padded(n % 100, 2) : QString();
            });
        }
    }
    return files.contains(path) ? files : QStringList{path};
}

} // namespace ceazip::core
