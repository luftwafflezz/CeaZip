// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/backends/SevenZipCommand
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/SevenZipCommand.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSet>
#include <QTest>

#include <atomic>
#include <chrono>
#include <thread>

using namespace ceazip::core;

namespace {

// Time allowed for the look-alike searches below: a sanitizer build runs
// them some twenty times slower (the old search took seconds even without).
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
constexpr qint64 kQuick = 15000;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
constexpr qint64 kQuick = 15000;
#else
constexpr qint64 kQuick = 1000;
#endif
#else
constexpr qint64 kQuick = 1000;
#endif

// Time allowed from cancel set to the search returning.
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
constexpr qint64 kCancelled = 1000;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
constexpr qint64 kCancelled = 1000;
#else
constexpr qint64 kCancelled = 50;
#endif
#else
constexpr qint64 kCancelled = 50;
#endif

// lookAlikesCancel(): cancelled at moments all along.
constexpr int kAllAlong = -2;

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

// Names with a 200-character shared text in them, 20000 not UTF-8, all
// selected, and every tenth's plain twin (expected: left out). Shapes: 0
// shared start, then a number, then '?'; 1 the same between two '?'; 2
// shared start, number, shared end; 3 shared start and end, each with its
// '?' at varied places.
void longNames(int shape, QList<ArchiveEntry> *entries, QStringList *selected, QStringList *expected)
{
    const int count = 20000;
    const QString shared = QStringLiteral("abcdefghij").repeated(20);
    const QChar odd = QChar::ReplacementCharacter;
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
                *entries << entry;
                *selected << entry.path;
            } else if (i % 10 == 0) {
                *entries << entry;
                *expected << entry.path;
            }
        }
    }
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
    // varied places in both a shared start and a shared end.
    void lookAlikesLong_data()
    {
        QTest::addColumn<int>("shape");
        QTest::addColumn<bool>("quick");
        // Told apart by the number before the last '?', looked up from its
        // end in the entries sorted backwards from there: one sort.
        QTest::newRow("shared start, '?' at the end") << 0 << true;
        QTest::newRow("'?' at both ends, one varied") << 1 << true;
        // Told apart by the number before the plain shared end: the same.
        QTest::newRow("shared start and plain end") << 2 << true;
        // The number sits between two '?' at varied places, and the starts
        // and ends around it match thousands each: found only in the
        // entries sorted from each pattern's own place (some 200 sorts of
        // 22000 entries). Slow, but found all the same (Cancel stops it).
        QTest::newRow("shared start and end") << 3 << false;
    }

    void lookAlikesLong()
    {
        QFETCH(int, shape);
        QFETCH(bool, quick);
        QList<ArchiveEntry> entries;
        QStringList selected;
        QStringList expected;
        longNames(shape, &entries, &selected, &expected);
        QString unnamed;
        QElapsedTimer timer;
        timer.start();
        const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed);
        const qint64 elapsed = timer.elapsed();
        qInfo("%lld ms", elapsed);
        QCOMPARE(alike, std::optional<QStringList>(expected));
        if (quick)
            QVERIFY2(elapsed < kQuick, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
    }

    // Slow shapes stop soon once cancel is set, at whatever stage they are
    // (gone through the names, sorting, checking, matching), measured from
    // another thread: nullopt, cancelled, nothing unnamed. 3: the slowest
    // shape above; 4: 20000 patterns with '*', each matched against each
    // entry; 5: one pattern with '*' against one long name, billions of
    // steps; 6: patterns with '*' against 300000 entries of 20 names (once
    // each name made a string of its own, freed in one long step when
    // cancelled); 7: 1500000 items selected, one not UTF-8 (once the sets
    // of those selected grew in long steps). Some all along: cancelled at
    // tenths of the time it takes uncancelled.
    void lookAlikesCancel_data()
    {
        QTest::addColumn<int>("shape");
        QTest::addColumn<int>("after");
        QTest::newRow("before") << 3 << -1;
        QTest::newRow("at once") << 3 << 0;
        QTest::newRow("5 ms") << 3 << 5;
        QTest::newRow("30 ms") << 3 << 30;
        QTest::newRow("100 ms") << 3 << 100;
        QTest::newRow("300 ms") << 3 << 300;
        QTest::newRow("'*', 30 ms") << 4 << 30;
        QTest::newRow("'*', 300 ms") << 4 << 300;
        QTest::newRow("one long match, 30 ms") << 5 << 30;
        QTest::newRow("one long match, 300 ms") << 5 << 300;
        QTest::newRow("'*', many names, all along") << 6 << kAllAlong;
        QTest::newRow("many selected, all along") << 7 << kAllAlong;
    }

    void lookAlikesCancel()
    {
        QFETCH(int, shape);
        QFETCH(int, after);
        QList<ArchiveEntry> entries;
        QStringList selected;
        QStringList expected;
        if (shape == 3) {
            longNames(3, &entries, &selected, &expected);
        } else if (shape == 4) {
            const QString shared = QStringLiteral("abcdefghij").repeated(20);
            for (int i = 0; i < 20000; ++i) {
                const QString number = QString::number(i).rightJustified(5, QLatin1Char('0'));
                QString odd = shared;
                odd[i % shared.size()] = QChar::ReplacementCharacter;
                ArchiveEntry entry;
                entry.path = QStringLiteral("d/*") + odd + number + QLatin1Char('*');
                entries << entry;
                selected << entry.path;
                entry.path = QStringLiteral("d/") + shared + number;
                entries << entry;
            }
        } else if (shape == 5) {
            ArchiveEntry entry;
            entry.path = QStringLiteral("a").repeated(1000000);
            entries << entry;
            selected << QLatin1Char('*') + QStringLiteral("a").repeated(5000) + QChar::ReplacementCharacter
                            + QLatin1Char('b');
        } else if (shape == 6) {
            // One path (shared), names of 6 letters.
            ArchiveEntry entry;
            entry.path = QStringLiteral("abcdef/").repeated(19) + QStringLiteral("abcdef");
            entries.fill(entry, 300000);
            for (int i = 0; i < 40; ++i)
                selected << QChar::ReplacementCharacter + QStringLiteral("*%1/*").arg(i);
        } else {
            selected.reserve(1500001);
            for (int i = 0; i < 1500000; ++i)
                selected << QStringLiteral("d/") + QString::number(i);
            selected << QStringLiteral("d/") + QChar::ReplacementCharacter + QStringLiteral("x");
            ArchiveEntry entry;
            entry.path = QStringLiteral("d/ax");
            entries << entry;
        }
        // Cancelled after ms (before it starts when negative).
        struct Run
        {
            bool finishedFirst = false;
            bool cancelled = false;
            bool alike = false;
            QString unnamed;
            qint64 elapsed = 0;
        };
        auto cancelAfter = [&entries, &selected](int ms) {
            std::atomic<bool> cancel(ms < 0);
            std::atomic<bool> done(false);
            Run run;
            std::optional<QStringList> alike;
            using Clock = std::chrono::steady_clock;
            Clock::time_point returned;
            std::thread worker([&]() {
                alike = sevenZipLookAlikes(selected, entries, &run.unnamed, &cancel, &run.cancelled);
                returned = Clock::now();
                done = true;
            });
            if (ms > 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(ms));
            run.finishedFirst = done;
            const Clock::time_point cancelledAt = Clock::now();
            cancel = true;
            worker.join();
            run.elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(returned - cancelledAt).count();
            run.alike = alike.has_value();
            return run;
        };
        QList<int> moments{after};
        if (after == kAllAlong) {
            QElapsedTimer timer;
            timer.start();
            QString unnamed;
            const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed);
            const qint64 whole = timer.elapsed();
            QVERIFY(alike);
            qInfo("%lld ms uncancelled", whole);
            moments.clear();
            for (int tenth = 1; tenth <= 8; ++tenth)
                moments << int(whole * tenth / 10);
        }
        int measured = 0;
        for (const int ms : std::as_const(moments)) {
            const Run run = cancelAfter(ms);
            // All along, one done a little sooner than timed is no cancel,
            // nor one past its last look at the flag when it was set.
            if (after == kAllAlong && (run.finishedFirst || (run.alike && !run.cancelled)))
                continue;
            QVERIFY2(!run.finishedFirst, "done before cancelled: the shape is no longer slow");
            ++measured;
            QVERIFY(run.cancelled);
            QVERIFY(!run.alike);
            QVERIFY(run.unnamed.isEmpty());
            if (ms >= 0)
                QVERIFY2(run.elapsed < kCancelled,
                         qPrintable(QStringLiteral("%1 ms after %2 ms").arg(run.elapsed).arg(ms)));
            qInfo("returned %lld ms after cancel at %d ms", run.elapsed, ms);
        }
        QVERIFY(measured > 0);
    }

    // Review finding: a fixed bound on the work refused archives as they
    // come, which the search went through in a fraction of a second.
    void lookAlikesRealistic_data()
    {
        QTest::addColumn<int>("shape");
        // 25000 photos in 10 folders, names in German with umlauts, all
        // selected in the flat view.
        QTest::newRow("camera names, all selected") << 0;
        // 300000 entries all selected, one of them not UTF-8; its plain
        // twin, not selected, is left out.
        QTest::newRow("one not UTF-8 among 300000") << 1;
        // The same with one in a hundred not UTF-8.
        QTest::newRow("1% not UTF-8 among 300000") << 2;
    }

    void lookAlikesRealistic()
    {
        QFETCH(int, shape);
        QRandomGenerator random(11);
        QList<ArchiveEntry> entries;
        QStringList selected;
        QStringList expected;
        auto add = [&entries](const QString &path) {
            ArchiveEntry entry;
            entry.path = path;
            entries << entry;
        };
        // Letters past ASCII as names that are not UTF-8 show them.
        auto undecodable = [](QString text) {
            for (QChar &c : text) {
                if (c.unicode() > 127)
                    c = QChar::ReplacementCharacter;
            }
            return text;
        };
        const QStringList words{QStringLiteral("\u00dcbersicht"), QStringLiteral("Caf\u00e9"),
                                QStringLiteral("Gr\u00f6\u00dfe"), QStringLiteral("M\u00e4dchen"),
                                QStringLiteral("Stra\u00dfe"), QStringLiteral("H\u00e4user"),
                                QStringLiteral("B\u00e4ckerei"), QStringLiteral("L\u00f6we"),
                                QStringLiteral("Z\u00fcrich"), QStringLiteral("Se\u00f1or"),
                                QStringLiteral("\u00c5ngstr\u00f6m"), QStringLiteral("na\u00efve"),
                                QStringLiteral("R\u00e9sum\u00e9"), QStringLiteral("Brot"), QStringLiteral("Haus")};
        auto word = [&random, &words]() { return words.at(random.bounded(int(words.size()))); };
        if (shape == 0) {
            QSet<QString> seen;
            QStringList folders;
            for (int i = 0; i < 10; ++i) {
                const QString top = undecodable(QStringLiteral("Projekt %1 %2").arg(word()).arg(2010 + i));
                const QString folder = top + QLatin1Char('/') + undecodable(word());
                folders << folder;
                add(top);
                add(folder);
            }
            while (entries.size() < 25000) {
                const QString path = folders.at(random.bounded(10)) + QLatin1Char('/')
                                     + undecodable(QStringLiteral("DSC_%1 %2.jpg")
                                                       .arg(random.bounded(100000), 5, 10, QLatin1Char('0'))
                                                       .arg(word()));
                if (seen.contains(path))
                    continue;
                seen.insert(path);
                add(path);
            }
        } else {
            for (int i = 0; i < 300000; ++i) {
                const QString number = QString::number(i).rightJustified(6, QLatin1Char('0'));
                const QString name = shape == 2 && i % 100 == 0 ? undecodable(word()) + QLatin1Char('_') + number
                                                                 : QStringLiteral("file") + number;
                add(QStringLiteral("d/%1/%2.txt").arg(i / 1000).arg(name));
            }
            if (shape == 1)
                add(QStringLiteral("d/7/caf\uFFFD.txt"));
        }
        for (const ArchiveEntry &entry : std::as_const(entries))
            selected << entry.path;
        if (shape == 1) {
            add(QStringLiteral("d/7/cafe.txt"));
            expected << QStringLiteral("d/7/cafe.txt");
        }
        QString unnamed;
        QElapsedTimer timer;
        timer.start();
        const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed);
        const qint64 elapsed = timer.elapsed();
        qInfo("%lld ms", elapsed);
        QCOMPARE(alike, std::optional<QStringList>(expected));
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
            const std::optional<QStringList> actual = sevenZipLookAlikes(selected, entries, &unnamed);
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
