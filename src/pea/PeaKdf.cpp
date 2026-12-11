// SPDX-License-Identifier: Zlib
//
// CeaZip: PEA key schedules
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

#include "pea/PeaKdf.h"

#include <botan/pwdhash.h>

#include <memory>
#include <string>

namespace ceazip::pea {

namespace {

// TX256Key / TXKey: key, then HMAC key or EAX nonce, then the verifier.
DerivedKey split(const QByteArray &bytes, int keySize)
{
    return {bytes.left(keySize), bytes.mid(keySize, keySize), bytes.mid(2 * keySize, 2)};
}

QByteArray pbkdf2(const std::string &hash, size_t iterations, const QByteArray &material, const QByteArray &salt,
                  int size)
{
    QByteArray out(size, Qt::Uninitialized);
    Botan::PasswordHashFamily::create_or_throw("PBKDF2(HMAC(" + hash + "))")
        ->from_params(iterations)
        ->derive_key(reinterpret_cast<uint8_t *>(out.data()), size_t(out.size()), material.constData(),
                     size_t(material.size()), reinterpret_cast<const uint8_t *>(salt.constData()),
                     size_t(salt.size()));
    return out;
}

QByteArray scrypt(size_t n, size_t r, size_t p, const QByteArray &material, const QByteArray &salt, int size)
{
    QByteArray out(size, Qt::Uninitialized);
    Botan::PasswordHashFamily::create_or_throw("Scrypt")
        ->from_params(n, r, p)
        ->derive_key(reinterpret_cast<uint8_t *>(out.data()), size_t(out.size()), material.constData(),
                     size_t(material.size()), reinterpret_cast<const uint8_t *>(salt.constData()),
                     size_t(salt.size()));
    return out;
}

} // namespace

DerivedKey deriveKey(Cipher cipher, KeySchedule schedule, int multiplier, const QByteArray &material,
                     const QByteArray &salt)
{
    constexpr int kSize256 = 32 + 32 + 2;
    switch (schedule) {
    case KeySchedule::Fcrypt128: // KeyIterations = 1000, SHA1.
        return split(pbkdf2("SHA-1", 1000, material, salt, 16 + 16 + 2), 16);
    case KeySchedule::Fcrypt256: // KeyIterations = 1000, Whirlpool.
        return split(pbkdf2("Whirlpool", 1000, material, salt, kSize256), 32);
    case KeySchedule::Pbkdf2:
    case KeySchedule::Scrypt:
    case KeySchedule::Hybrid:
        break;
    }
    // FC*_EAX256_initP
    const size_t m = size_t(multiplier);
    size_t memory = 64 * 1024;
    switch (multiplier) {
    case 1: memory = 128 * 1024; break;
    case 2: memory = 256 * 1024; break;
    case 3: memory = 512 * 1024; break;
    case 4: case 5: case 6: case 7: memory = 1024 * 1024; break;
    default: break;
    }
    size_t parallel = 1;
    switch (multiplier) {
    case 5: parallel = 2; break;
    case 6: parallel = 4; break;
    case 7: parallel = 8; break;
    default: break;
    }
    QByteArray bytes;
    switch (cipher) {
    case Cipher::Aes: // fcaes256
        bytes = schedule == KeySchedule::Pbkdf2
                    ? pbkdf2("Whirlpool", m * 100000 + 25000, material, salt, kSize256)
                    : scrypt(memory, 8, parallel, material, salt, kSize256);
        break;
    case Cipher::Twofish: // fctf256
        if (schedule == KeySchedule::Pbkdf2)
            bytes = pbkdf2("SHA-512", m * 100000 + 50000, material, salt, kSize256);
        else if (schedule == KeySchedule::Hybrid)
            bytes = scrypt(memory / 2, 16, parallel, material, salt, kSize256);
        else
            bytes = scrypt(memory, 8, parallel, material, salt, kSize256);
        break;
    case Cipher::Serpent: { // fcsp256
        size_t iterations = m * 100000 + 75000;
        if (schedule == KeySchedule::Hybrid) {
            static constexpr size_t kHybrid[] = {75000, 275000, 575000, 1075000, 2075000, 5075000, 10075000,
                                                 25075000};
            iterations = multiplier >= 1 && multiplier <= 7 ? kHybrid[multiplier] : 75000;
        }
        bytes = schedule == KeySchedule::Scrypt ? scrypt(memory, 8, parallel, material, salt, kSize256)
                                                : pbkdf2("SHA-3(512)", iterations, material, salt, kSize256);
        break;
    }
    }
    DerivedKey key = split(bytes, 32);
    bytes.fill(0);
    return key;
}

} // namespace ceazip::pea
