// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/ViewerZoom
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/ViewerZoom.h"

#include <QTest>

using namespace ceazip::app;

class TestViewerZoom : public QObject
{
    Q_OBJECT

private slots:
    // applyzoom's 23 steps, 5% to 1000%, 100% the 11th.
    void steps()
    {
        const QList<int> &all = zoomSteps();
        QCOMPARE(all.size(), 23);
        QCOMPARE(all.first(), 5);
        QCOMPARE(all.last(), 1000);
        QCOMPARE(all.indexOf(100), 10);
        QCOMPARE(all, (QList<int>{5, 10, 20, 25, 33, 40, 50, 67, 80, 87, 100, 115, 125, 150, 175, 200, 250, 300, 400,
                                  500, 600, 800, 1000}));
    }

    // In and out from any zoom: the next step past it, none past the
    // ends.
    void inAndOut()
    {
        QCOMPARE(zoomedIn(100), 115);
        QCOMPARE(zoomedOut(100), 87);
        QCOMPARE(zoomedIn(1000), 1000);
        QCOMPARE(zoomedOut(5), 5);
        // From a fitted zoom between steps.
        QCOMPARE(zoomedIn(42), 50);
        QCOMPARE(zoomedOut(42), 40);
    }

    // Fit: the whole image in the area; by width or height; "open": fit
    // only if larger, else 100%.
    void fits()
    {
        const QSize area(1000, 500);
        QCOMPARE(fitZoom(QSize(2000, 500), area, Fit::Whole), 50.0);
        QCOMPARE(fitZoom(QSize(1000, 2000), area, Fit::Whole), 25.0);
        QCOMPARE(fitZoom(QSize(500, 100), area, Fit::Whole), 200.0);
        QCOMPARE(fitZoom(QSize(2000, 4000), area, Fit::Width), 50.0);
        QCOMPARE(fitZoom(QSize(2000, 4000), area, Fit::Height), 12.5);
        QCOMPARE(fitZoom(QSize(500, 100), area, Fit::Open), 100.0);
        QCOMPARE(fitZoom(QSize(2000, 500), area, Fit::Open), 50.0);
        QCOMPARE(fitZoom(QSize(), area, Fit::Whole), 100.0);
    }

    // open_next_item and friends: no wrapping; past the last, the last.
    void navigation()
    {
        QCOMPARE(neighbour(5, 2, Step::Next), 3);
        QCOMPARE(neighbour(5, 4, Step::Next), 4);
        QCOMPARE(neighbour(5, 0, Step::Previous), 0);
        QCOMPARE(neighbour(5, 3, Step::Previous), 2);
        QCOMPARE(neighbour(5, 3, Step::First), 0);
        QCOMPARE(neighbour(5, 1, Step::Last), 4);
        QCOMPARE(neighbour(0, 0, Step::Next), -1);
        // After the shown image went (deleted), its place in a shorter
        // list: the one that followed it, or the new last.
        QCOMPARE(neighbour(3, 3, Step::Stay), 2);
        QCOMPARE(neighbour(3, 1, Step::Stay), 1);
    }
};

QTEST_GUILESS_MAIN(TestViewerZoom)
#include "tst_viewerzoom.moc"
