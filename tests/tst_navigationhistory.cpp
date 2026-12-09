// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/NavigationHistory
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/NavigationHistory.h"

#include <QTest>

using namespace ceazip::core;

namespace {

const Location kHome = diskLocation(QStringLiteral("/home/u"));
const Location kDocs = diskLocation(QStringLiteral("/home/u/docs"));
const Location kZip = archiveLocation(QStringLiteral("/home/u/a.zip"), QStringLiteral("x"));

} // namespace

class TestNavigationHistory : public QObject
{
    Q_OBJECT

private slots:
    void startsWithNothingBack()
    {
        const NavigationHistory history(kHome);
        QCOMPARE(history.current(), kHome);
        QVERIFY(!history.backTarget());
        QVERIFY(!history.forwardTarget());
    }

    void visitThenBack()
    {
        NavigationHistory history(kHome);
        history.visit(kZip);
        QCOMPARE(history.current(), kZip);
        QCOMPARE(history.backTarget(), std::optional<Location>(kHome));
        // Peeking does not move.
        QCOMPARE(history.current(), kZip);

        history.goBack();
        QCOMPARE(history.current(), kHome);
        QVERIFY(!history.backTarget());
        QCOMPARE(history.forwardTarget(), std::optional<Location>(kZip));

        history.goForward();
        QCOMPARE(history.current(), kZip);
        QCOMPARE(history.backTarget(), std::optional<Location>(kHome));
        QVERIFY(!history.forwardTarget());
    }

    void droppingTargets()
    {
        NavigationHistory history(kHome);
        history.visit(kZip);
        history.visit(kDocs);
        // kZip is gone: Back now reaches the place before it.
        history.dropBackTarget();
        QCOMPARE(history.current(), kDocs);
        QCOMPARE(history.backTarget(), std::optional<Location>(kHome));
        history.goBack();
        history.visit(kZip);
        history.goBack();
        QCOMPARE(history.forwardTarget(), std::optional<Location>(kZip));
        history.dropForwardTarget();
        QVERIFY(!history.forwardTarget());
        QCOMPARE(history.current(), kHome);
        // Nothing to drop: no change.
        history.dropForwardTarget();
        history.dropBackTarget();
        QCOMPARE(history.current(), kHome);
    }

    void replacingCurrent()
    {
        NavigationHistory history(kHome);
        history.visit(kZip);
        history.goBack();
        history.replaceCurrent(kDocs);
        QCOMPARE(history.current(), kDocs);
        // Back and Forward are as they were.
        QVERIFY(!history.backTarget());
        QCOMPARE(history.forwardTarget(), std::optional<Location>(kZip));
    }

    void visitClearsForward()
    {
        NavigationHistory history(kHome);
        history.visit(kZip);
        history.goBack();
        history.visit(kDocs);
        QVERIFY(!history.forwardTarget());
        QCOMPARE(history.backTarget(), std::optional<Location>(kHome));
    }

    void repeatedVisitAddsNothing()
    {
        NavigationHistory history(kHome);
        history.visit(kDocs);
        history.visit(kDocs);
        history.goBack();
        QCOMPARE(history.current(), kHome);
        QVERIFY(!history.backTarget());
    }

    void backLimit()
    {
        NavigationHistory history(diskLocation(QStringLiteral("/start")));
        for (int i = 0; i < 101; ++i)
            history.visit(diskLocation(QStringLiteral("/f%1").arg(i)));
        int steps = 0;
        while (history.backTarget()) {
            history.goBack();
            ++steps;
        }
        QCOMPARE(steps, NavigationHistory::kMaxBack);
        QCOMPARE(steps, 100);
        // 101 places went on the back stack (/start, /f0../f99); only the
        // oldest, /start, was dropped.
        QCOMPARE(history.current(), diskLocation(QStringLiteral("/f0")));
    }
};

QTEST_GUILESS_MAIN(TestNavigationHistory)
#include "tst_navigationhistory.moc"
