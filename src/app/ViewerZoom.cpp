// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the image viewer's zoom and navigation
//
// Translated to C++/Qt 6 from PeaZip's unitimgviewer.pas (applyzoom, open_next_item...)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "app/ViewerZoom.h"

#include <algorithm>

namespace ceazip::app {

const QList<int> &zoomSteps()
{
    static const QList<int> steps = {5,   10,  20,  25,  33,  40,  50,  67,  80,  87,  100, 115,
                                     125, 150, 175, 200, 250, 300, 400, 500, 600, 800, 1000};
    return steps;
}

double zoomedIn(double zoom)
{
    for (int step : zoomSteps()) {
        if (step > zoom + 0.001)
            return step;
    }
    return zoom;
}

double zoomedOut(double zoom)
{
    const QList<int> &steps = zoomSteps();
    for (auto step = steps.crbegin(); step != steps.crend(); ++step) {
        if (*step < zoom - 0.001)
            return *step;
    }
    return zoom;
}

double fitZoom(QSize image, QSize area, Fit fit)
{
    if (image.isEmpty() || area.isEmpty())
        return 100;
    const double byWidth = 100.0 * area.width() / image.width();
    const double byHeight = 100.0 * area.height() / image.height();
    switch (fit) {
    case Fit::Whole:
        return std::min(byWidth, byHeight);
    case Fit::Width:
        return byWidth;
    case Fit::Height:
        return byHeight;
    case Fit::Open:
        return std::min(100.0, std::min(byWidth, byHeight));
    }
    return 100;
}

int neighbour(int count, int current, Step step)
{
    if (count <= 0)
        return -1;
    switch (step) {
    case Step::First:
        return 0;
    case Step::Previous:
        return std::clamp(current - 1, 0, count - 1);
    case Step::Next:
        return std::clamp(current + 1, 0, count - 1);
    case Step::Last:
        return count - 1;
    case Step::Stay:
        return std::clamp(current, 0, count - 1);
    }
    return -1;
}

} // namespace ceazip::app
