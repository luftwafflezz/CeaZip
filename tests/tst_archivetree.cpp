// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/ArchiveTree
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/ArchiveTree.h"

#include <QElapsedTimer>
#include <QHash>
#include <QTest>

#include <utility>

using namespace ceazip::core;

namespace {

ArchiveListing listingOf(const QList<std::pair<QString, bool>> &items)
{
    ArchiveListing listing;
    listing.valid = true;
    for (const auto &[path, isFolder] : items) {
        ArchiveEntry entry;
        entry.path = path;
        entry.name = path.section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
        entry.isFolder = isFolder;
        listing.entries << entry;
    }
    return listing;
}

// Paths of the items directly inside folder, sorted.
QStringList childPaths(const ArchiveTree &tree, const QString &folder)
{
    QStringList paths;
    for (int index : tree.children(folder))
        paths << tree.items().at(index).path;
    paths.sort();
    return paths;
}

} // namespace

class TestArchiveTree : public QObject
{
    Q_OBJECT

private slots:
    // Review finding: a 117 KB zip with one entry 30000 folders deep
    // crashed CeaZip (a call per folder) after 1.6 GB (each folder's whole
    // path kept). Deeper than a path Linux can open: shown whole at the
    // top, its folders not made.
    void deepNamesStayCheap()
    {
        const QString deep = QStringLiteral("a/").repeated(30000) + QStringLiteral("f.txt");
        const QString usual = QStringLiteral("b/").repeated(100) + QStringLiteral("g.txt");
        const ArchiveTree tree(listingOf({{deep, false}, {usual, false}}));
        QCOMPARE(childPaths(tree, QString()), (QStringList{deep, QStringLiteral("b")}));
        QVERIFY(!tree.contains(QStringLiteral("a")));
        // Fewer than a few thousand folders made.
        QVERIFY(tree.items().size() < 200);
        QCOMPARE(childPaths(tree, QStringLiteral("b/").repeated(99) + QLatin1Char('b')), QStringList{usual});
    }

    // Review finding: under that limit, many entries each 2000 folders
    // deep still cost gigabytes. The folders made are capped in all: past
    // that, entries are shown whole at the top.
    void manyDeepNamesStayCheap()
    {
        QList<std::pair<QString, bool>> items;
        for (int i = 0; i < 300; ++i)
            items.append({QStringLiteral("%1/").arg(i) + QStringLiteral("a/").repeated(2040) + QStringLiteral("f"), false});
        const ArchiveTree tree(listingOf(items));
        qsizetype characters = 0;
        for (const ArchiveEntry &entry : tree.items())
            characters += entry.isFolder ? entry.path.size() : 0;
        QVERIFY2(characters < 64 * 1024 * 1024, qPrintable(QString::number(characters)));
        // Each entry still reachable: in its folder, or at the top.
        int found = 0;
        for (const ArchiveEntry &entry : tree.items())
            found += entry.isFolder ? 0 : 1;
        QCOMPARE(found, 300);
    }

    // Review finding: the cap counted the folders' keys only, but each
    // folder made up for "a/./././.../a/./././.../f" kept its spelled path,
    // far longer: 400 MB for one 400k-character entry.
    void spelledPathsStayCheap()
    {
        const QString part = QStringLiteral("a/") + QStringLiteral("./").repeated(50);
        QList<std::pair<QString, bool>> items;
        for (int i = 0; i < 4; ++i)
            items.append({QStringLiteral("%1/").arg(i) + part.repeated(1000) + QStringLiteral("f"), false});
        const ArchiveTree tree(listingOf(items));
        qsizetype characters = 0;
        for (int i = tree.listedCount(); i < tree.items().size(); ++i) {
            for (const QString &spelling : tree.spellings(i))
                characters += spelling.size();
        }
        QVERIFY2(characters < 16 * 1024 * 1024, qPrintable(QString::number(characters)));
        int found = 0;
        for (const ArchiveEntry &entry : tree.items())
            found += entry.isFolder ? 0 : 1;
        QCOMPARE(found, 4);
    }

    // Review finding: with "./d/f1" and "d/f2" in one tar, the folder made
    // up was "./d" only, and -i!./d extracted f1 alone, saying it was done.
    // It keeps each spelling.
    void madeUpFoldersKeepEachSpelling()
    {
        const ArchiveTree tree(listingOf({{"./d/e/f1", false}, {"d/e/f2", false}, {"./d/g", false},
                                          {"/d/e/f3", false}, {"x/y", false}}));
        QHash<QString, QStringList> spellings;
        for (int i = tree.listedCount(); i < tree.items().size(); ++i)
            spellings.insert(ArchiveTree::normalized(tree.items().at(i).path), tree.spellings(i));
        QCOMPARE(spellings.value(QStringLiteral("d")), (QStringList{"./d", "d", "/d"}));
        QCOMPARE(spellings.value(QStringLiteral("d/e")), (QStringList{"./d/e", "d/e", "/d/e"}));
        QCOMPARE(spellings.value(QStringLiteral("x")), QStringList{"x"});
        // Listed items: their path.
        QCOMPARE(tree.spellings(0), QStringList{"./d/e/f1"});
        // Spelled after one listed between ("d/e" here): the folders above
        // it as well.
        const ArchiveTree listed(listingOf({{"./d/e/f1", false}, {"d/e", true}, {"d/e/f2", false}, {"d/h", false}}));
        for (int i = listed.listedCount(); i < listed.items().size(); ++i) {
            if (ArchiveTree::normalized(listed.items().at(i).path) == QStringLiteral("d"))
                QCOMPARE(listed.spellings(i), (QStringList{"./d", "d"}));
        }
        // At most a few each.
        QList<std::pair<QString, bool>> many;
        for (int i = 0; i < 100; ++i)
            many.append({QStringLiteral("./").repeated(i) + QStringLiteral("m/f%1").arg(i), false});
        const ArchiveTree capped(listingOf(many));
        QVERIFY(capped.spellings(capped.items().size() - 1).size() <= 8);
    }

    // Review finding: a folder the tar lists itself ("d/") was found by
    // that name alone: with "d/f1" and "./d/f2" in it, -i!d extracted f1
    // and said done. Listed folders keep their children's spellings too.
    void listedFoldersKeepEachSpelling()
    {
        const ArchiveTree tree(listingOf({{"d/", true}, {"d/f1", false}, {"./d/f2", false}, {"./d/e/f3", false},
                                          {"d/e", true}}));
        QCOMPARE(tree.spellings(0), (QStringList{"d/", "./d"}));
        QCOMPARE(tree.spellings(4), (QStringList{"d/e", "./d/e"}));
        QVERIFY(tree.spelledFully(0));
        QVERIFY(tree.spelledFully(4));
        // Spelled more ways than kept: it, and the folders above it, say so.
        QList<std::pair<QString, bool>> many{{"top/", true}, {"top/m/", true}};
        for (int i = 0; i < 20; ++i)
            many.append({QStringLiteral("./").repeated(i) + QStringLiteral("top/m/f%1").arg(i), false});
        many.append({QStringLiteral("other/g"), false});
        const ArchiveTree capped(listingOf(many));
        QVERIFY(capped.spellings(1).size() <= 8);
        QVERIFY(!capped.spelledFully(0));
        QVERIFY(!capped.spelledFully(1));
        for (int i = capped.listedCount(); i < capped.items().size(); ++i)
            QVERIFY(capped.spelledFully(i)); // "other"
    }

    // Review finding: a folder listed again under another spelling ("./d/"
    // and "d/") is a row of its own in the flat view, but not the tree's
    // folder: its spellings were its path alone, said to be full, and
    // extracting it left ./d/f2 out. Its spellings are the folder's.
    void folderListedAgainHasTheFoldersSpellings()
    {
        const ArchiveTree tree(listingOf({{"./d/", true}, {"d/", true}, {"d/f1", false}, {"./d/f2", false}}));
        QCOMPARE(tree.listedItems(), (QList<int>{0, 1, 2, 3}));
        QCOMPARE(tree.spellings(0), (QStringList{"./d/", "d"}));
        QCOMPARE(tree.spellings(1), tree.spellings(0));
        QVERIFY(tree.spelledFully(1));
        // Its own spelling counts too, as a child's would.
        const ArchiveTree own(listingOf({{"./d/", true}, {"d/", true}, {"./d/f2", false}}));
        QCOMPARE(own.spellings(1), (QStringList{"./d/", "d"}));
        // Spelled more ways than kept: so is the one listed again.
        QList<std::pair<QString, bool>> many{{"top/", true}, {"./top/", true}};
        for (int i = 0; i < 20; ++i)
            many.append({QStringLiteral("./").repeated(i) + QStringLiteral("top/f%1").arg(i), false});
        const ArchiveTree capped(listingOf(many));
        QVERIFY(!capped.spelledFully(0));
        QVERIFY(!capped.spelledFully(1));
        QCOMPARE(capped.spellings(1), capped.spellings(0));
    }

    // Review finding: a folder made up for "./d/f" (tar) or "/abs/d/f" was
    // named "d" or "abs", which 7-Zip's -i! does not find: Extract selected
    // wrote nothing and said it was done. It keeps its children's spelling.
    void madeUpFoldersKeepTheirSpelling()
    {
        const ArchiveTree tree(listingOf({{"./d/f", false}, {"/abs/dir/g", false}, {"plain/h", false}}));
        QHash<QString, QString> paths;
        for (const ArchiveEntry &entry : tree.items()) {
            if (entry.isFolder)
                paths.insert(ArchiveTree::normalized(entry.path), entry.path);
        }
        QCOMPARE(paths.value(QStringLiteral("d")), QStringLiteral("./d"));
        QCOMPARE(paths.value(QStringLiteral("abs")), QStringLiteral("/abs"));
        QCOMPARE(paths.value(QStringLiteral("abs/dir")), QStringLiteral("/abs/dir"));
        QCOMPARE(paths.value(QStringLiteral("plain")), QStringLiteral("plain"));
    }

    // Review finding: "a//b/f" and "c/./d/f" made folders named "" and
    // ".", which could not be entered.
    void emptyAndDotNamesAreSkipped()
    {
        QCOMPARE(ArchiveTree::normalized(QStringLiteral("a//b/./f")), QStringLiteral("a/b/f"));
        QCOMPARE(ArchiveTree::normalized(QStringLiteral("./c/.")), QStringLiteral("c"));
        const ArchiveTree tree(listingOf({{"a//b/f1.txt", false}, {"c/./d/f2.txt", false}}));
        QStringList names;
        for (int i : tree.children(QStringLiteral("a")))
            names << tree.items().at(i).name;
        QCOMPARE(names, QStringList{QStringLiteral("b")});
        names.clear();
        for (int i : tree.children(QStringLiteral("c/d")))
            names << tree.items().at(i).name;
        QCOMPARE(names, QStringList{QStringLiteral("f2.txt")});
    }

    void allFoldersRecorded()
    {
        const ArchiveTree tree(listingOf({{"dir", true},
                                          {"dir/a.txt", false},
                                          {"dir/c d.txt", false},
                                          {"b.txt", false}}));
        QCOMPARE(childPaths(tree, QString()), (QStringList{"b.txt", "dir"}));
        QCOMPARE(childPaths(tree, "dir"), (QStringList{"dir/a.txt", "dir/c d.txt"}));
        QCOMPARE(tree.items().size(), 4);
        QCOMPARE(tree.listedCount(), 4);
        QVERIFY(tree.contains("dir"));
    }

    void noFoldersRecorded()
    {
        const ArchiveTree tree(listingOf({{"a/b/c.txt", false}}));
        QCOMPARE(tree.items().size(), 3);
        QCOMPARE(tree.listedCount(), 1);
        QCOMPARE(childPaths(tree, QString()), QStringList{"a"});
        QCOMPARE(childPaths(tree, "a"), QStringList{"a/b"});
        QCOMPARE(childPaths(tree, "a/b"), QStringList{"a/b/c.txt"});
        const ArchiveEntry &a = tree.items().at(tree.children(QString()).first());
        QVERIFY(a.isFolder);
        QCOMPARE(a.name, QStringLiteral("a"));
        const ArchiveEntry &b = tree.items().at(tree.children("a").first());
        QVERIFY(b.isFolder);
        QCOMPARE(b.name, QStringLiteral("b"));
        // The listed entry comes first and keeps its index.
        QCOMPARE(tree.items().first().path, QStringLiteral("a/b/c.txt"));
    }

    void leadingSlashAndDot()
    {
        const ArchiveTree tree(listingOf({{"/x/y.txt", false}, {"./z.txt", false}}));
        // The made-up folder "x" is spelled as its entry has it: 7-Zip finds
        // it by that name.
        QCOMPARE(childPaths(tree, QString()), (QStringList{"./z.txt", "/x"}));
        // Listed paths stay as listed: extraction needs them.
        QCOMPARE(childPaths(tree, "x"), QStringList{"/x/y.txt"});
    }

    void trailingSlash()
    {
        const ArchiveTree tree(listingOf({{"dir/", true}, {"dir/a.txt", false}}));
        QCOMPARE(tree.children(QString()).size(), 1);
        QCOMPARE(tree.items().size(), 2);
        QCOMPARE(childPaths(tree, "dir"), QStringList{"dir/a.txt"});
    }

    void duplicateFolder()
    {
        const ArchiveTree tree(listingOf({{"dir", true}, {"dir", true}, {"dir/a.txt", false}}));
        QCOMPARE(tree.children(QString()).size(), 1);
        QCOMPARE(childPaths(tree, "dir"), QStringList{"dir/a.txt"});
    }

    void dotEntryIsDropped()
    {
        // tar cf x.tar . lists the archive's own root as ".".
        const ArchiveTree tree(listingOf({{".", true}, {"./a.txt", false}, {"./d", true},
                                          {"./d/b.txt", false}}));
        QCOMPARE(childPaths(tree, QString()), (QStringList{"./a.txt", "./d"}));
        QVERIFY(!tree.contains("."));
        // The flat view lists every item but ".".
        QCOMPARE(tree.listedItems().size(), 3);
        for (int index : tree.listedItems())
            QVERIFY(tree.items().at(index).path != QStringLiteral("."));
    }

    void emptyArchive()
    {
        const ArchiveTree tree(listingOf({}));
        QVERIFY(tree.children(QString()).isEmpty());
        QVERIFY(tree.contains(QString()));
        QVERIFY(!tree.contains("nope"));
        QVERIFY(ArchiveTree().contains(QString()));
        QVERIFY(ArchiveTree().children(QString()).isEmpty());
    }

    void normalized_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("expected");
        QTest::newRow("plain") << "a/b" << "a/b";
        QTest::newRow("leading slash") << "/a/b" << "a/b";
        QTest::newRow("dot slash") << "./a" << "a";
        QTest::newRow("trailing slash") << "a/b/" << "a/b";
        QTest::newRow("root") << "/" << "";
        QTest::newRow("dot") << "." << "";
        QTest::newRow("dot slash") << "./" << "";
    }

    void normalized()
    {
        QFETCH(QString, path);
        QFETCH(QString, expected);
        QCOMPARE(ArchiveTree::normalized(path), expected);
    }

    void largeArchiveBuildsQuickly()
    {
        QList<std::pair<QString, bool>> items;
        items.reserve(200000);
        for (int i = 0; i < 200000; ++i)
            items.append({QStringLiteral("f%1/g%2/file%3.txt").arg(i % 1000).arg(i % 7).arg(i), false});
        const ArchiveListing listing = listingOf(items);

        QElapsedTimer timer;
        timer.start();
        const ArchiveTree tree(listing);
        const qint64 elapsed = timer.elapsed();

        QCOMPARE(tree.listedCount(), 200000);
        QCOMPARE(tree.children(QString()).size(), 1000);
        QCOMPARE(tree.children("f3").size(), 7);
#ifdef NDEBUG
        QVERIFY2(elapsed < 1000, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
#else
        Q_UNUSED(elapsed);
#endif
    }
};

QTEST_GUILESS_MAIN(TestArchiveTree)
#include "tst_archivetree.moc"
