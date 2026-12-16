// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/PathList
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/PathList.h"

#include <QTest>

using namespace ceazip::core;

class TestPathList : public QObject
{
    Q_OBJECT

private slots:
    // copypaths: one per line, folders ending in "/".
    void onDisk()
    {
        QCOMPARE(pathsToCopy(QStringLiteral("/home/u"), false,
                             {{QStringLiteral("/home/u/a.txt"), false}, {QStringLiteral("/home/u/docs"), true}}),
                 (QStringList{QStringLiteral("/home/u/a.txt"), QStringLiteral("/home/u/docs/")}));
    }

    // Nothing selected: the place shown.
    void nothingSelected()
    {
        QCOMPARE(pathsToCopy(QStringLiteral("/home/u"), false, {}), QStringList{QStringLiteral("/home/u")});
        QCOMPARE(pathsToCopy(QStringLiteral("/x/a.7z/dir"), true, {}), QStringList{QStringLiteral("/x/a.7z/dir")});
    }

    // In an archive: where, a blank line, then the paths inside it.
    void inArchive()
    {
        QCOMPARE(pathsToCopy(QStringLiteral("/x/a.7z"), true,
                             {{QStringLiteral("dir/b.txt"), false}, {QStringLiteral("dir/sub"), true}}),
                 (QStringList{QStringLiteral("/x/a.7z"), QString(), QStringLiteral("dir/b.txt"),
                              QStringLiteral("dir/sub/")}));
    }

    // A folder already ending in "/" (the root) gets no second one.
    void noDoubleSlash()
    {
        QCOMPARE(pathsToCopy(QStringLiteral("/"), false, {{QStringLiteral("/"), true}}), QStringList{QStringLiteral("/")});
    }
};

QTEST_GUILESS_MAIN(TestPathList)
#include "tst_pathlist.moc"
