// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: random passwords and keyfiles
//
// Translated to C++/Qt 6 from PeaZip's unitkf.pas (gen_pw, ButtonKFClick)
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

#include <QString>

namespace ceazip::core {

// gen_pw's two kinds: letters and digits only (as some services want), or
// every printable ASCII character but the space and the quotes.
enum class PasswordCharacters { LettersAndDigits, Printable };

// A password of length characters, each drawn evenly from the kernel's
// random numbers (getrandom), not from PeaZip's sampled mouse moves.
QString randomPassword(int length, PasswordCharacters characters);

// A keyfile: 256 random bytes (2048 bits, as PeaZip's), readable by its
// owner only; false, with error set, when it cannot be written.
bool writeKeyfile(const QString &path, QString *error);

} // namespace ceazip::core
