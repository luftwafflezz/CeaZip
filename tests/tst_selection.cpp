// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/Selection
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Selection.h"

#include <QTest>

using namespace ceazip::core;

namespace {

SelectItem file(const QString &name, std::optional<quint64> size, const QString &modified,
                std::optional<quint64> packed = std::nullopt, const QString &attributes = QString())
{
    SelectItem item;
    item.name = name;
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    item.type = dot > 0 ? name.mid(dot) : QString();
    item.size = size;
    item.packed = packed;
    item.modified = modified;
    item.attributes = attributes;
    return item;
}

SelectItem folder(const QString &name, const QString &modified)
{
    SelectItem item;
    item.name = name;
    item.folder = true;
    item.type = QStringLiteral("/");
    item.modified = modified;
    return item;
}

const QDateTime kNow(QDate(2026, 12, 11), QTime(15, 30, 0));

QList<bool> none(qsizetype n)
{
    return QList<bool>(n, false);
}

} // namespace

class TestSelection : public QObject
{
    Q_OBJECT

private slots:
    // Like the current item (PeaZip's select_by): its type, first letter
    // (either case, or this case), attributes.
    void likeTheCurrentItem()
    {
        const QList<SelectItem> items = {
            file(QStringLiteral("a.txt"), 1, QStringLiteral("2026-01-01 00:00:00"), {}, QStringLiteral("A")),
            file(QStringLiteral("B.txt"), 1, QStringLiteral("2026-01-01 00:00:00")),
            file(QStringLiteral("b.log"), 1, QStringLiteral("2026-01-01 00:00:00"), {}, QStringLiteral("A")),
            folder(QStringLiteral("bin"), QStringLiteral("2026-01-01 00:00:00")),
        };
        QCOMPARE(selectBy(items, 0, SelectBy::Type, SelectMode::Replace, none(4), kNow),
                 (QList<bool>{true, true, false, false}));
        QCOMPARE(selectBy(items, 2, SelectBy::FirstLetter, SelectMode::Replace, none(4), kNow),
                 (QList<bool>{false, true, true, true}));
        QCOMPARE(selectBy(items, 2, SelectBy::FirstLetterCase, SelectMode::Replace, none(4), kNow),
                 (QList<bool>{false, false, true, true}));
        QCOMPARE(selectBy(items, 0, SelectBy::Attributes, SelectMode::Replace, none(4), kNow),
                 (QList<bool>{true, false, true, false}));
    }

    // Select, add to, or take from the selection (apply_select).
    void modes()
    {
        const QList<SelectItem> items = {
            file(QStringLiteral("a.txt"), 1, QString()),
            file(QStringLiteral("b.log"), 1, QString()),
            file(QStringLiteral("c.txt"), 1, QString()),
            file(QStringLiteral("d.log"), 1, QString()),
        };
        const QList<bool> before = {false, true, true, false};
        QCOMPARE(selectBy(items, 0, SelectBy::Type, SelectMode::Replace, before, kNow),
                 (QList<bool>{true, false, true, false}));
        QCOMPARE(selectBy(items, 0, SelectBy::Type, SelectMode::Add, before, kNow),
                 (QList<bool>{true, true, true, false}));
        QCOMPARE(selectBy(items, 0, SelectBy::Type, SelectMode::Subtract, before, kNow),
                 (QList<bool>{false, true, false, false}));
    }

    // Dates against now: this year, month, ISO week, day, hour.
    void datesAgainstNow()
    {
        const QList<SelectItem> items = {
            file(QStringLiteral("1"), 1, QStringLiteral("2026-12-11 15:01:00")),
            file(QStringLiteral("2"), 1, QStringLiteral("2026-12-11 09:00:00")),
            file(QStringLiteral("3"), 1, QStringLiteral("2026-12-07 09:00:00")), // Monday, same week.
            file(QStringLiteral("4"), 1, QStringLiteral("2026-12-06 09:00:00")), // Sunday before.
            file(QStringLiteral("5"), 1, QStringLiteral("2026-01-02 00:00:00")),
            file(QStringLiteral("6"), 1, QStringLiteral("2025-12-11 15:00:00")),
            file(QStringLiteral("7"), 1, QString()), // No date: never.
        };
        const auto pick = [&](SelectBy by) { return selectBy(items, 0, by, SelectMode::Replace, none(7), kNow); };
        QCOMPARE(pick(SelectBy::ThisHour), (QList<bool>{true, false, false, false, false, false, false}));
        QCOMPARE(pick(SelectBy::Today), (QList<bool>{true, true, false, false, false, false, false}));
        QCOMPARE(pick(SelectBy::ThisWeek), (QList<bool>{true, true, true, false, false, false, false}));
        QCOMPARE(pick(SelectBy::ThisMonth), (QList<bool>{true, true, true, true, false, false, false}));
        QCOMPARE(pick(SelectBy::ThisYear), (QList<bool>{true, true, true, true, true, false, false}));
    }

    // Dates against the current item's.
    void datesAgainstTheCurrentItem()
    {
        const QList<SelectItem> items = {
            file(QStringLiteral("1"), 1, QStringLiteral("2024-05-05 10:00:00")),
            file(QStringLiteral("2"), 1, QStringLiteral("2024-05-05 10:30:00")),
            file(QStringLiteral("3"), 1, QStringLiteral("2024-05-06 10:00:00")),
            file(QStringLiteral("4"), 1, QStringLiteral("2024-05-04 10:00:00")),
            file(QStringLiteral("5"), 1, QString()),
        };
        const auto pick = [&](SelectBy by) { return selectBy(items, 0, by, SelectMode::Replace, none(5), kNow); };
        QCOMPARE(pick(SelectBy::SameHour), (QList<bool>{true, true, false, false, false}));
        QCOMPARE(pick(SelectBy::SameDay), (QList<bool>{true, true, false, false, false}));
        QCOMPARE(pick(SelectBy::SameWeek), (QList<bool>{true, true, false, true, false})); // Sun 5, Sat 4; Mon 6 not.
        QCOMPARE(pick(SelectBy::SameMonth), (QList<bool>{true, true, true, true, false}));
        QCOMPARE(pick(SelectBy::Newer), (QList<bool>{false, true, true, false, false}));
        QCOMPARE(pick(SelectBy::NewerOrSame), (QList<bool>{true, true, true, false, false}));
        QCOMPARE(pick(SelectBy::SameDate), (QList<bool>{true, false, false, false, false}));
        QCOMPARE(pick(SelectBy::OlderOrSame), (QList<bool>{true, false, false, true, false}));
        QCOMPARE(pick(SelectBy::Older), (QList<bool>{false, false, false, true, false}));
    }

    // Sizes: fixed ranges and against the current item; folders and
    // unknown sizes never match.
    void sizes()
    {
        QList<SelectItem> items = {
            file(QStringLiteral("a"), 1000, QString()),
            file(QStringLiteral("b"), 0, QString()),
            file(QStringLiteral("c"), 102400, QString()),
            file(QStringLiteral("d"), 102401, QString()),
            file(QStringLiteral("e"), 104857601, QString()),
            file(QStringLiteral("f"), 1099, QString()),
            file(QStringLiteral("g"), std::nullopt, QString()),
            folder(QStringLiteral("h"), QString()),
        };
        // Folders, even with a size (some archives give one), never match.
        items.last().size = 1000;
        const auto pick = [&](SelectBy by) { return selectBy(items, 0, by, SelectMode::Replace, none(8), kNow); };
        QCOMPARE(pick(SelectBy::Empty), (QList<bool>{false, true, false, false, false, false, false, false}));
        QCOMPARE(pick(SelectBy::UpTo100K), (QList<bool>{true, true, true, false, false, true, false, false}));
        QCOMPARE(pick(SelectBy::UpTo10M), (QList<bool>{false, false, false, true, false, false, false, false}));
        QCOMPARE(pick(SelectBy::UpTo100M), (QList<bool>{false, false, false, false, false, false, false, false}));
        QCOMPARE(pick(SelectBy::Over100M), (QList<bool>{false, false, false, false, true, false, false, false}));
        QCOMPARE(pick(SelectBy::Similar10), (QList<bool>{true, false, false, false, false, true, false, false}));
        // 10%: 900 to 1100 included.
        const QList<SelectItem> edges = {file(QStringLiteral("a"), 1000, QString()), file(QStringLiteral("b"), 900, QString()),
                                         file(QStringLiteral("c"), 899, QString()), file(QStringLiteral("d"), 1100, QString()),
                                         file(QStringLiteral("e"), 1101, QString())};
        QCOMPARE(selectBy(edges, 0, SelectBy::Similar10, SelectMode::Replace, none(5), kNow),
                 (QList<bool>{true, true, false, true, false}));
        QCOMPARE(pick(SelectBy::Smaller), (QList<bool>{false, true, false, false, false, false, false, false}));
        QCOMPARE(pick(SelectBy::SmallerOrSame), (QList<bool>{true, true, false, false, false, false, false, false}));
        QCOMPARE(pick(SelectBy::SameSize), (QList<bool>{true, false, false, false, false, false, false, false}));
        QCOMPARE(pick(SelectBy::LargerOrSame), (QList<bool>{true, false, true, true, true, true, false, false}));
        QCOMPARE(pick(SelectBy::Larger), (QList<bool>{false, false, true, true, true, true, false, false}));
        // 50%: from half to one and a half times.
        const QList<SelectItem> similar = {file(QStringLiteral("a"), 100, QString()), file(QStringLiteral("b"), 50, QString()),
                                           file(QStringLiteral("c"), 150, QString()), file(QStringLiteral("d"), 151, QString())};
        QCOMPARE(selectBy(similar, 0, SelectBy::Similar50, SelectMode::Replace, none(4), kNow),
                 (QList<bool>{true, true, true, false}));
    }

    // The same, by packed size; items without one never match.
    void packedSizes()
    {
        const QList<SelectItem> items = {
            file(QStringLiteral("a"), 5000, QString(), 100),
            file(QStringLiteral("b"), 100, QString(), 5000),
            file(QStringLiteral("c"), 100, QString()),
        };
        QCOMPARE(selectBy(items, 0, SelectBy::Larger, SelectMode::Replace, none(3), kNow, SizeOf::Packed),
                 (QList<bool>{false, true, false}));
        QCOMPARE(selectBy(items, 0, SelectBy::Larger, SelectMode::Replace, none(3), kNow),
                 (QList<bool>{false, false, false}));
    }

    // Runs of selected rows, as [first, last] pairs: one selection range
    // each, so selecting thousands of rows stays fast.
    void runs()
    {
        QCOMPARE(selectionRuns({}), (QList<std::pair<int, int>>{}));
        QCOMPARE(selectionRuns({false, false}), (QList<std::pair<int, int>>{}));
        QCOMPARE(selectionRuns({true, true, false, true, false, true, true, true}),
                 (QList<std::pair<int, int>>{{0, 1}, {3, 3}, {5, 7}}));
        QCOMPARE(selectionRuns(QList<bool>(20000, true)), (QList<std::pair<int, int>>{{0, 19999}}));
    }

    // No current item, or one out of range: nothing changes.
    void noCurrentItem()
    {
        const QList<SelectItem> items = {file(QStringLiteral("a.txt"), 1, QString())};
        QCOMPARE(selectBy(items, -1, SelectBy::Type, SelectMode::Replace, {true}, kNow), QList<bool>{true});
        QCOMPARE(selectBy(items, 1, SelectBy::Type, SelectMode::Replace, {true}, kNow), QList<bool>{true});
    }
};

QTEST_GUILESS_MAIN(TestSelection)
#include "tst_selection.moc"
