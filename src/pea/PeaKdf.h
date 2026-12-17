// SPDX-License-Identifier: Zlib
//
// CeaZip: PEA key schedules: the cipher key, EAX nonce and password
// verifier from a password
//
// Translated to C++ from PeaZip's fcrypta.pas, fcryptt.pas, fcrypts.pas,
// fcaes256.pas, fctf256.pas and fcsp256.pas (the FC*_init and FC*_initP key
// schedules), https://github.com/peazip/PeaZip, revision a0fcc32. The
// ciphers, hashes, PBKDF2 and scrypt are Botan's, not translated.
//
// This is an altered version of the original source: translated from Free
// Pascal to C++ by _luftwaffle and CeaZip contributors, 2026.
//
// Original notice:
//
// (C) Copyright 2003-2008 Wolfgang Ehrhardt, Giorgio Tani
//
// This software is provided 'as-is', without any express or implied warranty.
// In no event will the authors be held liable for any damages arising from
// the use of this software.
//
// Permission is granted to anyone to use this software for any purpose,
// including commercial applications, and to alter it and redistribute it
// freely, subject to the following restrictions:
//
// 1. The origin of this software must not be misrepresented; you must not
//    claim that you wrote the original software. If you use this software in
//    a product, an acknowledgment in the product documentation would be
//    appreciated but is not required.
//
// 2. Altered source versions must be plainly marked as such, and must not be
//    misrepresented as being the original software.
//
// 3. This notice may not be removed or altered from any source distribution.
//
// (fcrypta.pas, fcryptt.pas and fcrypts.pas carry the same notice with
// Wolfgang Ehrhardt alone.)

#pragma once

#include <QByteArray>

#include <functional>
#include <optional>

namespace ceazip::pea {

enum class Cipher { Aes, Twofish, Serpent };

enum class KeySchedule {
    Fcrypt128, // HMAC, EAX, TF, SP: FC*_init of fcrypta/fcryptt/fcrypts.
    Fcrypt256, // EAX256, TF256, SP256: FC*_EAX256_init.
    Pbkdf2, // TRI cascades: FC*_EAX256_initP 'pbkdf2'.
    Scrypt, // SRI cascades: 'scrypt'.
    Hybrid, // HRI cascades: 'hybrid'.
};

struct DerivedKey
{
    QByteArray key; // 16 or 32 bytes.
    QByteArray nonce; // EAX nonce, or the HMAC key: as long as the key.
    QByteArray verifier; // 2 bytes, as stored in the crypto subheader.
};

// From the key material (password, headers, keyfile) and the 12-byte salt;
// multiplier is the archive header's iteration multiplier (0-7). keepGoing
// is asked every few thousand PBKDF2 iterations (and before scrypt); when it
// returns false, nothing is returned.
std::optional<DerivedKey> deriveKey(Cipher cipher, KeySchedule schedule, int multiplier,
                                    const QByteArray &material, const QByteArray &salt,
                                    const std::function<bool()> &keepGoing = {});

// Scrypt derivations still running after their stop (Botan's cannot stop
// midway): at most two, waited for when the process ends.
int scryptThreadsRunning();

} // namespace ceazip::pea
