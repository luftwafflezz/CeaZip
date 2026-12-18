// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/backends/SevenZipCommand
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/SevenZipCommand.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSet>
#include <QTest>

using namespace ceazip::core;

namespace {

// Time allowed for the look-alike searches below: a sanitizer build runs
// them some twenty times slower (the old search took seconds even without).
#if defined(__SANITIZE_ADDRESS__)
constexpr qint64 kQuick = 15000;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
constexpr qint64 kQuick = 15000;
#else
constexpr qint64 kQuick = 1000;
#endif
#else
constexpr qint64 kQuick = 1000;
#endif

// '?' any one character, '*' any run of them: plainly, for reference.
bool wildcardMatches(QStringView pattern, QStringView name)
{
    if (pattern.isEmpty())
        return name.isEmpty();
    if (pattern.front() == QLatin1Char('*'))
        return wildcardMatches(pattern.mid(1), name) || (!name.isEmpty() && wildcardMatches(pattern, name.mid(1)));
    return !name.isEmpty() && (pattern.front() == QLatin1Char('?') || pattern.front() == name.front())
           && wildcardMatches(pattern.mid(1), name.mid(1));
}

// sevenZipLookAlikes() as its header says, each pattern against each entry.
std::optional<QStringList> referenceLookAlikes(const QStringList &selected, const QList<ArchiveEntry> &entries,
                                               QString *unnamed)
{
    auto under = [](const QString &path, const QString &folder) {
        return path == folder || path.startsWith(folder + QLatin1Char('/'));
    };
    QStringList excluded;
    for (const QString &item : selected) {
        if (!item.contains(QChar::ReplacementCharacter))
            continue;
        QString pattern = item;
        pattern.replace(QChar::ReplacementCharacter, QLatin1Char('?'));
        const QStringList parts = pattern.split(QLatin1Char('/'));
        for (const ArchiveEntry &entry : entries) {
            const QStringList names = entry.path.split(QLatin1Char('/'));
            bool matches = names.size() >= parts.size();
            for (qsizetype p = 0; matches && p < parts.size(); ++p)
                matches = wildcardMatches(parts.at(p), names.at(p));
            if (!matches)
                continue;
            const QString alike = names.mid(0, parts.size()).join(QLatin1Char('/'));
            if (alike == item || excluded.contains(alike))
                continue;
            if (std::any_of(selected.cbegin(), selected.cend(),
                            [&](const QString &chosen) { return under(alike, chosen); }))
                continue;
            if (hasWildcards(alike) || alike.contains(QChar::ReplacementCharacter)
                || std::any_of(selected.cbegin(), selected.cend(),
                               [&](const QString &chosen) { return under(chosen, alike); })) {
                if (unnamed)
                    *unnamed = alike;
                return std::nullopt;
            }
            excluded << alike;
        }
    }
    return excluded;
}

} // namespace

class TestSevenZipCommand : public QObject
{
    Q_OBJECT

private slots:
    // The '?' for a name that is not UTF-8 matches others: they are left
    // out by name, unless selected; refused when that cannot be done.
    void lookAlikes()
    {
        QList<ArchiveEntry> entries;
        for (const char *path : {"caf\xef\xbf\xbd.txt", "cafe.txt", "cafX.txt", "sub/cafe.txt", "d\xef\xbf\xbd",
                                 "d\xef\xbf\xbd/f", "de/f", "dx", "dx/g", "a*b"}) {
            ArchiveEntry entry;
            entry.path = QString::fromUtf8(path);
            entries << entry;
        }
        const QString odd = QStringLiteral("caf\uFFFD.txt");
        QString unnamed;
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("cafe.txt")}, entries, &unnamed), std::optional<QStringList>(QStringList()));
        QCOMPARE(sevenZipLookAlikes({odd}, entries, &unnamed),
                 std::optional<QStringList>(QStringList{"cafe.txt", "cafX.txt"}));
        QCOMPARE(sevenZipLookAlikes({odd, QStringLiteral("cafe.txt")}, entries, &unnamed),
                 std::optional<QStringList>(QStringList{"cafX.txt"}));
        // A folder: what is in its look-alikes goes with them.
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("d\uFFFD")}, entries, &unnamed),
                 std::optional<QStringList>(QStringList{"de", "dx"}));
        // A look-alike holding something selected cannot be left out.
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("d\uFFFD"), QStringLiteral("dx/g")}, entries, &unnamed),
                 std::optional<QStringList>());
        QCOMPARE(unnamed, QStringLiteral("dx"));
        // Nor one 7-Zip would read as a pattern itself.
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("a\uFFFDb")}, entries, &unnamed), std::optional<QStringList>());
        QCOMPARE(unnamed, QStringLiteral("a*b"));
    }

    // Many names that are not UTF-8 selected among many entries: quick
    // (each was matched against every entry: seconds on the GUI thread).
    void lookAlikesMany()
    {
        const int count = 20000;
        QList<ArchiveEntry> entries;
        QStringList selected;
        QStringList expected;
        for (int i = 0; i < count; ++i) {
            const QString number = QString::number(i).rightJustified(5, QLatin1Char('0'));
            ArchiveEntry entry;
            entry.path = QStringLiteral("d/f\uFFFD") + number + QStringLiteral(".txt");
            entries << entry;
            selected << entry.path;
            if (i % 10 == 0) {
                entry.path = QStringLiteral("d/fX") + number + QStringLiteral(".txt");
                entries << entry;
                expected << entry.path;
            }
        }
        QString unnamed;
        QElapsedTimer timer;
        timer.start();
        const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed);
        const qint64 elapsed = timer.elapsed();
        QCOMPARE(alike, std::optional<QStringList>(expected));
        QVERIFY2(elapsed < kQuick, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
    }

    // Review finding: still slow when the names' undecodable characters
    // sit at varied places, each place a table of its own.
    void lookAlikesVaried_data()
    {
        QTest::addColumn<int>("shortest");
        QTest::addColumn<int>("longest");
        QTest::newRow("16") << 16 << 16;
        QTest::newRow("8 to 40") << 8 << 40;
    }

    void lookAlikesVaried()
    {
        QFETCH(int, shortest);
        QFETCH(int, longest);
        QRandomGenerator random(1234);
        const QString letters = QStringLiteral("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
        QList<ArchiveEntry> entries;
        QStringList selected;
        for (int i = 0; i < 20000; ++i) {
            const int length = shortest + int(random.bounded(longest - shortest + 1));
            QString name;
            for (int c = 0; c < length; ++c)
                name += letters.at(random.bounded(int(letters.size())));
            for (int k = 0; k < 3; ++k)
                name[random.bounded(length)] = QChar::ReplacementCharacter;
            ArchiveEntry entry;
            entry.path = QStringLiteral("d/") + name;
            entries << entry;
            selected << entry.path;
        }
        QString unnamed;
        QElapsedTimer timer;
        timer.start();
        const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed);
        const qint64 elapsed = timer.elapsed();
        QVERIFY(alike.has_value());
        QVERIFY2(elapsed < kQuick, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
    }

    // Review finding: names sharing a long start (or end), each with its
    // undecodable character at another place in it, sorted the entries
    // once per place: seconds on the GUI thread.
    void lookAlikesShared_data()
    {
        QTest::addColumn<bool>("sharedStart");
        QTest::newRow("start") << true;
        QTest::newRow("end") << false;
    }

    void lookAlikesShared()
    {
        QFETCH(bool, sharedStart);
        const int count = 20000;
        const QString shared = QStringLiteral("abcdefghij").repeated(20);
        QList<ArchiveEntry> entries;
        QStringList selected;
        QStringList expected;
        for (int i = 0; i < count; ++i) {
            const QString number = QString::number(i).rightJustified(5, QLatin1Char('0'));
            QString odd = shared;
            odd[i % shared.size()] = QChar::ReplacementCharacter;
            QString alike = shared;
            alike[i % shared.size()] = QLatin1Char('X');
            ArchiveEntry entry;
            entry.path = QStringLiteral("d/") + (sharedStart ? odd + number : number + odd);
            entries << entry;
            selected << entry.path;
            if (i % 10 == 0) {
                entry.path = QStringLiteral("d/") + (sharedStart ? alike + number : number + alike);
                entries << entry;
                expected << entry.path;
            }
        }
        QString unnamed;
        QElapsedTimer timer;
        timer.start();
        const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed);
        const qint64 elapsed = timer.elapsed();
        QCOMPARE(alike, std::optional<QStringList>(expected));
        QVERIFY2(elapsed < kQuick, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
    }

    // Review finding: still slow with an undecodable character ending each
    // name too (no plain end to look up), or at both ends, or with one at
    // varied places in both a shared start and a shared end. Some shapes
    // cannot be told apart quickly at all: refused then, but quickly.
    void lookAlikesLong_data()
    {
        QTest::addColumn<int>("shape");
        QTest::addColumn<bool>("refused");
        // Told apart by the number before the last '?', looked up from its
        // end in the entries sorted backwards from there: one sort.
        QTest::newRow("shared start, '?' at the end") << 0 << false;
        QTest::newRow("'?' at both ends, one varied") << 1 << false;
        // Told apart by the number before the plain shared end: the same.
        QTest::newRow("shared start and plain end") << 2 << false;
        // The number sits between two '?' at varied places, and the starts
        // and ends around it match thousands each: found only in the
        // entries sorted from each pattern's own place (some 200 sorts of
        // 22000 entries, comparing some 100 characters each), far over
        // the bound.
        QTest::newRow("shared start and end") << 3 << true;
    }

    void lookAlikesLong()
    {
        QFETCH(int, shape);
        QFETCH(bool, refused);
        const int count = 20000;
        const QString shared = QStringLiteral("abcdefghij").repeated(20);
        const QChar odd = QChar::ReplacementCharacter;
        QList<ArchiveEntry> entries;
        QStringList selected;
        QStringList expected;
        // The shared text with c at place.
        auto with = [&shared](qsizetype place, QChar c) {
            QString made = shared;
            made[place] = c;
            return made;
        };
        for (int i = 0; i < count; ++i) {
            const QString number = QString::number(i).rightJustified(5, QLatin1Char('0'));
            const qsizetype place = i % shared.size();
            const qsizetype endPlace = (i * 7 / shared.size()) % shared.size();
            for (const QChar c : {odd, QChar(QLatin1Char('X'))}) {
                const QChar end = c == odd ? odd : QChar(QLatin1Char('Z'));
                QString path;
                switch (shape) {
                case 0:
                    path = with(place, c) + number + end;
                    break;
                case 1:
                    path = end + with(place, c) + number + end;
                    break;
                case 2:
                    path = with(place, c) + number + shared;
                    break;
                default:
                    path = with(place, c) + number + with(endPlace, c);
                    break;
                }
                ArchiveEntry entry;
                entry.path = QStringLiteral("d/") + path;
                if (c == odd) {
                    entries << entry;
                    selected << entry.path;
                } else if (i % 10 == 0) {
                    entries << entry;
                    expected << entry.path;
                }
            }
        }
        QString unnamed;
        bool tooMany = false;
        QElapsedTimer timer;
        timer.start();
        const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed, &tooMany);
        const qint64 elapsed = timer.elapsed();
        qInfo("%lld ms", elapsed);
        if (refused) {
            QVERIFY(!alike);
            QVERIFY(tooMany);
            QVERIFY(unnamed.isEmpty());
        } else {
            QCOMPARE(alike, std::optional<QStringList>(expected));
            QVERIFY(!tooMany);
        }
        QVERIFY2(elapsed < kQuick, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
    }

    // The same names, in the same order, as each pattern matched against
    // each entry: random archives of few letters, so many look alike.
    void lookAlikesMatchReference()
    {
        QRandomGenerator random(42);
        const QString letters = QStringLiteral("ab?*\uFFFD");
        // Some rounds' names share a long start, or end, or both, with an
        // undecodable character at varied places in them; or have one at
        // their end, or at both ends.
        const QString shared = QStringLiteral("abaabbab");
        int sharing = 0;
        auto name = [&random, &letters, &shared, &sharing]() {
            QString made;
            const int length = 1 + int(random.bounded(3));
            for (int c = 0; c < length; ++c) {
                // Mostly plain letters.
                const int pick = int(random.bounded(10));
                made += letters.at(pick < 7 ? pick % 2 : pick - 5);
            }
            auto common = [&random, &shared]() {
                QString text = shared;
                if (random.bounded(2) == 0)
                    text[random.bounded(int(text.size()))] = QChar::ReplacementCharacter;
                return text;
            };
            // Mostly undecodable, else a plain letter.
            auto edge = [&random]() {
                return random.bounded(4) == 0 ? QStringLiteral("a") : QString(QChar::ReplacementCharacter);
            };
            switch (sharing) {
            case 1:
                return common() + made;
            case 2:
                return made + common();
            case 3:
                return common() + made + common();
            case 4:
                return common() + made + edge();
            case 5:
                return edge() + common() + made + edge();
            default:
                return made;
            }
        };
        int named = 0;
        int refused = 0;
        for (int round = 0; round < 20000; ++round) {
            sharing = round % 6;
            QList<ArchiveEntry> entries;
            QSet<QString> paths;
            // Some large enough to be narrowed by range, not checked one by
            // one (over 16 of a length), with many selected: sorted then.
            const bool large = random.bounded(4) == 0;
            const int count = 1 + int(random.bounded(large ? 300 : 30));
            for (int i = 0; i < count; ++i) {
                QString path = name();
                const int depth = int(random.bounded(3));
                for (int d = 0; d < depth; ++d)
                    path += QLatin1Char('/') + name();
                if (paths.contains(path))
                    continue;
                paths.insert(path);
                ArchiveEntry entry;
                entry.path = path;
                entries << entry;
            }
            QStringList selected;
            for (const ArchiveEntry &entry : std::as_const(entries)) {
                if (random.bounded(4) < (large ? 3 : 1))
                    selected << entry.path;
            }
            // Folders above entries, selected as the tree has them.
            if (random.bounded(4) == 0 && !entries.isEmpty()) {
                const QString path = entries.at(random.bounded(int(entries.size()))).path;
                if (path.contains(QLatin1Char('/')))
                    selected << path.section(QLatin1Char('/'), 0, 0);
            }
            QString unnamed;
            QString expectedUnnamed;
            const std::optional<QStringList> expected = referenceLookAlikes(selected, entries, &expectedUnnamed);
            bool tooMany = true;
            const std::optional<QStringList> actual = sevenZipLookAlikes(selected, entries, &unnamed, &tooMany);
            QVERIFY(!tooMany);
            QVERIFY2(actual == expected, qPrintable(QStringLiteral("round %1: %2 for %3")
                                                        .arg(round)
                                                        .arg(actual ? actual->join(QLatin1Char('|')) : unnamed)
                                                        .arg(selected.join(QLatin1Char('|')))));
            if (!expected)
                QCOMPARE(unnamed, expectedUnnamed);
            named += expected && !expected->isEmpty();
            refused += !expected;
        }
        // Both kinds of answer were checked, often.
        QVERIFY2(named > 500 && refused > 500, qPrintable(QStringLiteral("%1 %2").arg(named).arg(refused)));
    }

    void list()
    {
        // -spd: the archive's name is a name ("q*.7z" is not also qZ.7z).
        const QStringList expected{"l", "-slt", "-bb0", "-bsp0", "-spd", "--", "-odd name.7z"};
        QCOMPARE(sevenZipListArguments(QStringLiteral("-odd name.7z")), expected);
    }

    void test()
    {
        const QStringList expected{"t", "-bb1", "-bse1", "-bsp2", "-spd", "--", "/tmp/a.zip"};
        QCOMPARE(sevenZipTestArguments(QStringLiteral("/tmp/a.zip")), expected);
    }

    void extractDefaults()
    {
        SevenZipExtractOptions options;
        options.outputDirectory = QStringLiteral("/home/u/out");
        const QStringList expected{"x", "-aos", "-o/home/u/out", "-bb1", "-bse1", "-bsp2", "-spd", "--", "a.7z"};
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options), expected);
    }

    void extractWithoutPaths()
    {
        SevenZipExtractOptions options;
        options.keepPaths = false;
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options).first(),
                 QStringLiteral("e"));
    }

    void extractNoOutputDirectory()
    {
        const QStringList args =
            sevenZipExtractArguments(QStringLiteral("a.7z"), SevenZipExtractOptions());
        for (const QString &arg : args)
            QVERIFY2(!arg.startsWith(QStringLiteral("-o")), qPrintable(arg));
    }

    void overwritePolicy_data()
    {
        QTest::addColumn<OverwritePolicy>("policy");
        QTest::addColumn<QString>("expected");
        QTest::newRow("skip") << OverwritePolicy::Skip << "-aos";
        QTest::newRow("rename extracted") << OverwritePolicy::RenameExtracted << "-aou";
        QTest::newRow("rename existing") << OverwritePolicy::RenameExisting << "-aot";
        QTest::newRow("overwrite") << OverwritePolicy::Overwrite << "-aoa";
    }

    void overwritePolicy()
    {
        QFETCH(OverwritePolicy, policy);
        QFETCH(QString, expected);
        SevenZipExtractOptions options;
        options.overwrite = policy;
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options).at(1), expected);
    }

    void outputDirectoryIsCleaned_data()
    {
        QTest::addColumn<QString>("dir");
        QTest::addColumn<QString>("expected");
        QTest::newRow("trailing slash") << "/home/u/out/" << "-o/home/u/out";
        QTest::newRow("dot segments") << "/home/u/./x/../out" << "-o/home/u/out";
        QTest::newRow("root stays whole") << "/" << "-o/";
    }

    void outputDirectoryIsCleaned()
    {
        QFETCH(QString, dir);
        QFETCH(QString, expected);
        SevenZipExtractOptions options;
        options.outputDirectory = dir;
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options).at(2), expected);
    }

    void selectedItemsBecomeIncludeFilters()
    {
        SevenZipExtractOptions options;
        options.items = {QStringLiteral("dir"), QStringLiteral("dir two/a b.txt")};
        const QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        const qsizetype end = args.indexOf(QStringLiteral("--"));
        QVERIFY(end > 0);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir")) >= 0);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir")) < end);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir two/a b.txt")) >= 0);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir two/a b.txt")) < end);
        QCOMPARE(args.last(), QStringLiteral("a.7z"));
        // Names are names: '*' and '?' in them match only themselves.
        QVERIFY(args.indexOf(QStringLiteral("-spd")) >= 0);
        QVERIFY(args.indexOf(QStringLiteral("-spd")) < end);
    }

    // PeaZip's advanced filters (unitadvf): include only and exclude
    // wildcards, through the subfolders by default (-ir!, -xr!). 7-Zip
    // matches no wildcard under -spd, so names are patterns then.
    void filtersWhenExtracting()
    {
        SevenZipExtractOptions options;
        options.filters.enabled = true;
        options.filters.includeOnly = {QStringLiteral("*.txt"), QString()};
        options.filters.exclude = {QStringLiteral("*.log")};
        QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        const qsizetype end = args.indexOf(QStringLiteral("--"));
        QVERIFY(args.indexOf(QStringLiteral("-ir!*.txt")) >= 0 && args.indexOf(QStringLiteral("-ir!*.txt")) < end);
        QVERIFY(args.indexOf(QStringLiteral("-xr!*.log")) >= 0 && args.indexOf(QStringLiteral("-xr!*.log")) < end);
        QCOMPARE(args.filter(QStringLiteral("-ir!")).size(), 1); // Empty lines left out.
        QVERIFY(!args.contains(QStringLiteral("-spd")));
        options.filters.includeRecursive = false;
        options.filters.excludeRecursive = false;
        args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(args.contains(QStringLiteral("-i!*.txt")));
        QVERIFY(args.contains(QStringLiteral("-x!*.log")));
        // Turned off: none.
        options.filters.enabled = false;
        args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(!args.contains(QStringLiteral("-i!*.txt")));
        QVERIFY(!args.contains(QStringLiteral("-x!*.log")));
    }

    // Selected items: only the exclusions apply (an include would add to
    // them), and -spd is left out, so items must have no wildcards.
    void filtersWithSelectedItems()
    {
        SevenZipExtractOptions options;
        options.items = {QStringLiteral("dir")};
        options.filters.enabled = true;
        options.filters.includeOnly = {QStringLiteral("*.txt")};
        options.filters.exclude = {QStringLiteral("*.log")};
        const QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(args.contains(QStringLiteral("-i!dir")));
        QVERIFY(args.contains(QStringLiteral("-xr!*.log")));
        QVERIFY(!args.contains(QStringLiteral("-ir!*.txt")));
        QVERIFY(!args.contains(QStringLiteral("-spd")));
        QVERIFY(hasWildcards(QStringLiteral("a*b")));
        QVERIFY(hasWildcards(QStringLiteral("dir/a?")));
        QVERIFY(!hasWildcards(QStringLiteral("dir/a [b]")));
    }

    // Include-only patterns are not used with selected items: nothing
    // needs patterns, so -spd stays.
    void includeOnlyWithSelectedItemsKeepsNames()
    {
        SevenZipExtractOptions options;
        options.items = {QStringLiteral("a*b")};
        options.filters.enabled = true;
        options.filters.includeOnly = {QStringLiteral("*.txt")};
        const QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(args.contains(QStringLiteral("-spd")));
        QVERIFY(!sevenZipReadsPatterns(args));
        options.filters.exclude = {QStringLiteral("*.log")};
        QVERIFY(sevenZipReadsPatterns(sevenZipExtractArguments(QStringLiteral("a.7z"), options)));
    }

    void passwordInput()
    {
        QCOMPARE(sevenZipPasswordInput(QStringLiteral("secret")), QByteArray("secret\n"));
        QCOMPARE(sevenZipPasswordInput(QString()), QByteArray("default\n"));
        QCOMPARE(sevenZipPasswordInput(QStringLiteral("pässwörd")),
                 QStringLiteral("pässwörd\n").toUtf8());
    }

    void wrongPassword()
    {
        QVERIFY(sevenZipOutputReportsWrongPassword(
            QStringLiteral("ERROR: a.7z : Cannot open encrypted archive. Wrong password?")));
        QVERIFY(sevenZipOutputReportsWrongPassword(
            QStringLiteral("ERROR: Wrong password : dir/a.txt")));
        QVERIFY(!sevenZipOutputReportsWrongPassword(
            QStringLiteral("ERROR: a.txt : Cannot open the file as archive")));
    }
};

QTEST_GUILESS_MAIN(TestSevenZipCommand)
#include "tst_sevenzipcommand.moc"
