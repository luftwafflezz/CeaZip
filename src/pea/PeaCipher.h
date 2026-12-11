// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: decrypts and authenticates encrypted PEA streams
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (init_AE256_control_algo, init_AE128_control_algo, update_control_algo, finish_control_algo, authenticate_stream)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-10. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#pragma once

#include <QByteArray>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

namespace ceazip::pea {

class StreamCipher
{
public:
    virtual ~StreamCipher() = default;

    // For an encryption code (0x30-0x33, 0x41-0x4C), else nullptr.
    static std::unique_ptr<StreamCipher> create(quint8 code, int multiplier);

    // The crypto subheaders' total size (16 per cipher).
    virtual int subheaderSize() const = 0;
    enum class Opened { Yes, WrongPassword, Stopped };
    // Derives the keys from the key material (password, the archive's first
    // 22 bytes, keyfile) and the subheaders; keepGoing is asked as it goes.
    virtual Opened open(const QByteArray &material, const QByteArray &subheaders,
                        const std::function<bool()> &keepGoing) = 0;
    // Writing: makes random salts and the keys from the key material;
    // returns the subheaders to store (nullopt when keepGoing stopped it).
    virtual std::optional<QByteArray> seal(const QByteArray &material, const std::function<bool()> &keepGoing) = 0;
    // A cascade's 1-128 bytes of padding come before the data.
    virtual bool padded() const = 0;
    // Decrypts in place, in stream order.
    virtual void decrypt(QByteArray *data) = 0;
    // Encrypts in place, in stream order (after seal).
    virtual void encrypt(QByteArray *data) = 0;
    virtual int tagSize() const = 0;
    // The stream tag of what was decrypted (call once, at the end).
    virtual QByteArray tag() = 0;
};

} // namespace ceazip::pea
