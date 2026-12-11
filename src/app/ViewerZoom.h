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

#pragma once

#include <QList>
#include <QSize>

namespace ceazip::app {

// applyzoom's steps, in percent.
const QList<int> &zoomSteps();

// The next step in or out from zoom (any value): the first step past it;
// zoom itself at the ends.
double zoomedIn(double zoom);
double zoomedOut(double zoom);

// Fit the whole image in the area, its width, its height, or as an image
// is opened: the whole image if larger than the area, else 100%.
enum class Fit { Whole, Width, Height, Open };
double fitZoom(QSize image, QSize area, Fit fit);

// Moving among count images from current; Stay: current's place after it
// went from the list. -1 when there are none.
enum class Step { First, Previous, Next, Last, Stay };
int neighbour(int count, int current, Step step);

} // namespace ceazip::app
