// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/PeaZipConf
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/PeaZipConf.h"
#include "core/PeaZipConfSchema.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <optional>

using namespace ceazip::core;

namespace {

QString name(std::string_view n)
{
    return QString::fromLatin1(n.data(), qsizetype(n.size()));
}

struct ConfOptions
{
    // Groups written in full; the rest of the layout is left out.
    std::optional<int> groups;
    // Write the blank and label lines of the next group, but not its values.
    bool cutInsideNextGroup = false;
    // Replace one group's label.
    std::optional<int> renamedGroup;
    bool bom = true;
    QString newline = QStringLiteral("\n");
};

// A conf.txt in PeaZip's layout, every value "v:<name>".
QString makeConf(const ConfOptions &options = {})
{
    QStringList lines;
    for (std::string_view n : peazipConfThemeNames())
        lines << QStringLiteral("v:") + name(n);
    const auto groups = peazipConfGroups();
    const int count = options.groups.value_or(int(groups.size()));
    for (int i = 0; i < int(groups.size()) && i <= count; ++i) {
        const PeaZipConfGroup &group = groups[std::size_t(i)];
        if (i == count && !options.cutInsideNextGroup)
            break;
        if (group.blankBefore)
            lines << QString();
        lines << (options.renamedGroup == i ? QStringLiteral("[renamed]") : name(group.label));
        if (i == count)
            break;
        for (std::string_view n : group.names)
            lines << QStringLiteral("v:") + name(n);
    }
    QString text = lines.join(options.newline) + options.newline;
    if (options.bom)
        text.prepend(QChar(0xFEFF));
    return text;
}

int indexOfGroupWith(std::string_view n)
{
    const auto groups = peazipConfGroups();
    for (std::size_t i = 0; i < groups.size(); ++i) {
        for (std::string_view candidate : groups[i].names) {
            if (candidate == n)
                return int(i);
        }
    }
    return -1;
}

} // namespace

class TestPeaZipConf : public QObject
{
    Q_OBJECT

private slots:
    void fullFile()
    {
        const PeaZipConfData data = parsePeaZipConf(makeConf());
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfLayout);
        QCOMPARE(data.groupsRead, int(peazipConfGroups().size()));
        QCOMPARE(data.value(QStringLiteral("theme_path")), QStringLiteral("v:theme_path"));
        QCOMPARE(data.value(QStringLiteral("temperature")), QStringLiteral("v:temperature"));
        QCOMPARE(data.value(QStringLiteral("lang_file")), QStringLiteral("v:lang_file"));
        QCOMPARE(data.value(QStringLiteral("extopt7z")), QStringLiteral("v:extopt7z"));
        QCOMPARE(data.value(QStringLiteral("srec8")), QStringLiteral("v:srec8"));
        QCOMPARE(data.value(QStringLiteral("algo_7zenc")), QStringLiteral("v:algo_7zenc"));
    }

    void stopsAtMismatchedLabel()
    {
        const int renamed = indexOfGroupWith("extopt7z");
        ConfOptions options;
        options.renamedGroup = renamed;
        const PeaZipConfData data = parsePeaZipConf(makeConf(options));
        QCOMPARE(data.stop, PeaZipConfData::Stop::LabelMismatch);
        QCOMPARE(data.groupsRead, renamed);
        QCOMPARE(data.expectedLabel,
                 QStringLiteral("[overwrite / skip policy using 7z binary]"));
        QCOMPARE(data.foundLabel, QStringLiteral("[renamed]"));
        QVERIFY(!data.contains(QStringLiteral("extopt7z")));
        // Groups after the mismatch are not read either.
        QVERIFY(!data.contains(QStringLiteral("algo_7zenc")));
        // Groups before it are.
        QCOMPARE(data.value(QStringLiteral("indir")), QStringLiteral("v:indir"));
    }

    void endOfFile()
    {
        ConfOptions options;
        options.groups = 50;
        const PeaZipConfData data = parsePeaZipConf(makeConf(options));
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfFile);
        QCOMPARE(data.groupsRead, 50);
    }

    void endOfFileInsideGroup()
    {
        ConfOptions options;
        options.groups = 50;
        options.cutInsideNextGroup = true;
        const PeaZipConfData data = parsePeaZipConf(makeConf(options));
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfFile);
        QCOMPARE(data.groupsRead, 50);
        for (std::string_view n : peazipConfGroups()[50].names)
            QVERIFY(!data.contains(name(n)));
    }

    void endOfFileInThemeBlock()
    {
        const PeaZipConfData data =
            parsePeaZipConf(QStringLiteral("themes/x/theme.txt\nthemes/x/\n"));
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfFile);
        QCOMPARE(data.groupsRead, 0);
        QCOMPARE(data.value(QStringLiteral("graphicsfolder")), QStringLiteral("themes/x/"));
        QVERIFY(!data.contains(QStringLiteral("lang_file")));
    }

    void crlf()
    {
        ConfOptions options;
        options.newline = QStringLiteral("\r\n");
        const PeaZipConfData data = parsePeaZipConf(makeConf(options));
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfLayout);
        QCOMPARE(data.value(QStringLiteral("extopt7z")), QStringLiteral("v:extopt7z"));
        QCOMPARE(data.value(QStringLiteral("theme_path")), QStringLiteral("v:theme_path"));
    }

    void noBom()
    {
        ConfOptions options;
        options.bom = false;
        const PeaZipConfData data = parsePeaZipConf(makeConf(options));
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfLayout);
        QCOMPARE(data.value(QStringLiteral("theme_path")), QStringLiteral("v:theme_path"));
    }

    void emptyValuesAreKept()
    {
        QString text = makeConf();
        text.replace(QStringLiteral("v:srec3\n"), QStringLiteral("\n"));
        const PeaZipConfData data = parsePeaZipConf(text);
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfLayout);
        QVERIFY(data.contains(QStringLiteral("srec3")));
        QCOMPARE(data.value(QStringLiteral("srec3")), QString());
    }

    void readsFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("conf.txt"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(makeConf().toUtf8());
        file.close();
        const PeaZipConfData data = readPeaZipConf(path);
        QCOMPARE(data.stop, PeaZipConfData::Stop::EndOfLayout);
        QCOMPARE(data.value(QStringLiteral("extopt7z")), QStringLiteral("v:extopt7z"));
    }

    void cannotRead()
    {
        const PeaZipConfData data = readPeaZipConf(QStringLiteral("/nonexistent/conf.txt"));
        QCOMPARE(data.stop, PeaZipConfData::Stop::CannotRead);
        QCOMPARE(data.groupsRead, 0);
        QVERIFY(data.values.isEmpty());
    }

    void findUsesXdgConfigHome()
    {
        QTemporaryDir dir;
        const QByteArray saved = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(dir.path()));
        QCOMPARE(findPeaZipConf(), QString());
        QDir(dir.path()).mkpath(QStringLiteral("peazip"));
        QFile file(dir.filePath(QStringLiteral("peazip/conf.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QCOMPARE(findPeaZipConf(), dir.filePath(QStringLiteral("peazip/conf.txt")));
        if (saved.isEmpty())
            qunsetenv("XDG_CONFIG_HOME");
        else
            qputenv("XDG_CONFIG_HOME", saved);
    }

    void findFallsBackToHome()
    {
        QTemporaryDir dir;
        const QByteArray savedXdg = qgetenv("XDG_CONFIG_HOME");
        const QByteArray savedHome = qgetenv("HOME");
        qunsetenv("XDG_CONFIG_HOME");
        qputenv("HOME", QFile::encodeName(dir.path()));
        QDir(dir.path()).mkpath(QStringLiteral(".config/peazip"));
        QFile file(dir.filePath(QStringLiteral(".config/peazip/conf.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        const QString found = findPeaZipConf();
        qputenv("HOME", savedHome);
        if (!savedXdg.isEmpty())
            qputenv("XDG_CONFIG_HOME", savedXdg);
        QCOMPARE(found, dir.filePath(QStringLiteral(".config/peazip/conf.txt")));
    }
};

QTEST_GUILESS_MAIN(TestPeaZipConf)
#include "tst_peazipconf.moc"
