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

#include "pea/PeaCipher.h"

#include "pea/PeaKdf.h"

#include <QRandomGenerator>

#include <botan/hash.h>
#include <botan/mac.h>
#include <botan/stream_cipher.h>

#include <array>
#include <string>
#include <vector>

namespace ceazip::pea {

namespace {

const uint8_t *bytes(const QByteArray &data)
{
    return reinterpret_cast<const uint8_t *>(data.constData());
}

std::string botanName(Cipher cipher)
{
    switch (cipher) {
    case Cipher::Aes: return "AES";
    case Cipher::Twofish: return "Twofish";
    case Cipher::Serpent: return "Serpent";
    }
    return {};
}

// One cipher's running state over the stream.
class Layer
{
public:
    virtual ~Layer() = default;
    virtual void decrypt(QByteArray *data) = 0;
    virtual void encrypt(QByteArray *data) = 0;
    virtual QByteArray tag() = 0;
};

// EAX (Bellare, Rogaway, Wagner) over a 128-bit block cipher, no
// associated data: Ehrhardt's AES_EAX, TF_EAX and SP_EAX. Kept apart from
// Botan's EAX mode as PeaZip needs the tags themselves (a cascade's tag is
// a hash of three).
class EaxLayer : public Layer
{
public:
    EaxLayer(Cipher cipher, const DerivedKey &key)
    {
        // AES has one name per key size; Twofish and Serpent take any.
        const std::string name = cipher == Cipher::Aes ? "AES-" + std::to_string(key.key.size() * 8)
                                                       : botanName(cipher);
        m_mac = Botan::MessageAuthenticationCode::create_or_throw("CMAC(" + name + ")");
        m_mac->set_key(bytes(key.key), size_t(key.key.size()));
        m_nonceTag = omac(0, key.nonce);
        m_headerTag = omac(1, QByteArray());
        m_ctr = Botan::StreamCipher::create_or_throw("CTR-BE(" + name + ")");
        m_ctr->set_key(bytes(key.key), size_t(key.key.size()));
        m_ctr->set_iv(m_nonceTag.data(), m_nonceTag.size());
        m_mac->update(block(2).data(), 16);
    }

    void decrypt(QByteArray *data) override
    {
        auto *p = reinterpret_cast<uint8_t *>(data->data());
        m_mac->update(p, size_t(data->size()));
        m_ctr->cipher1(p, size_t(data->size()));
    }

    void encrypt(QByteArray *data) override
    {
        auto *p = reinterpret_cast<uint8_t *>(data->data());
        m_ctr->cipher1(p, size_t(data->size()));
        m_mac->update(p, size_t(data->size()));
    }

    QByteArray tag() override
    {
        std::vector<uint8_t> tag(16);
        m_mac->final(tag.data());
        QByteArray out(16, Qt::Uninitialized);
        for (int i = 0; i < 16; ++i)
            out[i] = char(tag[size_t(i)] ^ m_nonceTag[size_t(i)] ^ m_headerTag[size_t(i)]);
        return out;
    }

private:
    static std::array<uint8_t, 16> block(uint8_t t)
    {
        std::array<uint8_t, 16> b{};
        b[15] = t;
        return b;
    }

    std::vector<uint8_t> omac(uint8_t t, const QByteArray &data)
    {
        m_mac->update(block(t).data(), 16);
        m_mac->update(bytes(data), size_t(data.size()));
        std::vector<uint8_t> out(16);
        m_mac->final(out.data());
        return out;
    }

    std::unique_ptr<Botan::MessageAuthenticationCode> m_mac;
    std::unique_ptr<Botan::StreamCipher> m_ctr;
    std::vector<uint8_t> m_nonceTag;
    std::vector<uint8_t> m_headerTag;
};

// Ehrhardt's fcrypta HMAC mode: AES-128 counter mode from a zero counter,
// HMAC-SHA1 over the ciphertext, cut to 16 bytes.
class HmacLayer : public Layer
{
public:
    explicit HmacLayer(const DerivedKey &key)
    {
        m_mac = Botan::MessageAuthenticationCode::create_or_throw("HMAC(SHA-1)");
        m_mac->set_key(bytes(key.nonce), size_t(key.nonce.size()));
        m_ctr = Botan::StreamCipher::create_or_throw("CTR-BE(AES-128)");
        m_ctr->set_key(bytes(key.key), size_t(key.key.size()));
        const std::array<uint8_t, 16> zero{};
        m_ctr->set_iv(zero.data(), zero.size());
    }

    void decrypt(QByteArray *data) override
    {
        auto *p = reinterpret_cast<uint8_t *>(data->data());
        m_mac->update(p, size_t(data->size()));
        m_ctr->cipher1(p, size_t(data->size()));
    }

    void encrypt(QByteArray *data) override
    {
        auto *p = reinterpret_cast<uint8_t *>(data->data());
        m_ctr->cipher1(p, size_t(data->size()));
        m_mac->update(p, size_t(data->size()));
    }

    QByteArray tag() override
    {
        std::vector<uint8_t> mac(m_mac->output_length());
        m_mac->final(mac.data());
        return QByteArray(reinterpret_cast<const char *>(mac.data()), 16);
    }

private:
    std::unique_ptr<Botan::MessageAuthenticationCode> m_mac;
    std::unique_ptr<Botan::StreamCipher> m_ctr;
};

// The salt and verifier of a crypto subheader (pea_parse_crypto_subheader:
// its first 2 bytes are not read).
QByteArray salt(const QByteArray &subheader)
{
    return subheader.mid(2, 12);
}

QByteArray verifier(const QByteArray &subheader)
{
    return subheader.mid(14, 2);
}

// A subheader as pea_*_subhdr writes it: 2 zero bytes, the salt, the
// verifier (zero in a cascade's first two).
QByteArray subheader(const QByteArray &salt, const QByteArray &verifier)
{
    return QByteArray(2, '\0') + salt + verifier;
}

// generate_salt's place: 12 bytes from the system's secure source.
QByteArray newSalt()
{
    QByteArray salt(12, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(salt.data()), 3);
    return salt;
}

// HMAC, EAX, TF, SP, EAX256, TF256, SP256: one cipher.
class SingleCipher : public StreamCipher
{
public:
    SingleCipher(Cipher cipher, KeySchedule schedule, bool hmac)
        : m_cipher(cipher)
        , m_schedule(schedule)
        , m_hmac(hmac)
    {
    }

    int subheaderSize() const override { return 16; }
    bool padded() const override { return false; }
    int tagSize() const override { return 16; }

    Opened open(const QByteArray &material, const QByteArray &subheaders,
                const std::function<bool()> &keepGoing) override
    {
        std::optional<DerivedKey> derived = deriveKey(m_cipher, m_schedule, 0, material, salt(subheaders), keepGoing);
        if (!derived)
            return Opened::Stopped;
        DerivedKey &key = *derived;
        const bool right = key.verifier == verifier(subheaders);
        if (right) {
            if (m_hmac)
                m_layer = std::make_unique<HmacLayer>(key);
            else
                m_layer = std::make_unique<EaxLayer>(m_cipher, key);
        }
        key.key.fill(0);
        key.nonce.fill(0);
        return right ? Opened::Yes : Opened::WrongPassword;
    }

    std::optional<QByteArray> seal(const QByteArray &material, const std::function<bool()> &keepGoing) override
    {
        const QByteArray salt = newSalt();
        std::optional<DerivedKey> key = deriveKey(m_cipher, m_schedule, 0, material, salt, keepGoing);
        if (!key)
            return std::nullopt;
        if (m_hmac)
            m_layer = std::make_unique<HmacLayer>(*key);
        else
            m_layer = std::make_unique<EaxLayer>(m_cipher, *key);
        key->key.fill(0);
        key->nonce.fill(0);
        return subheader(salt, key->verifier);
    }

    void decrypt(QByteArray *data) override { m_layer->decrypt(data); }
    void encrypt(QByteArray *data) override { m_layer->encrypt(data); }
    QByteArray tag() override { return m_layer->tag(); }

private:
    Cipher m_cipher;
    KeySchedule m_schedule;
    bool m_hmac;
    std::unique_ptr<Layer> m_layer;
};

// TRI, SRI and HRI cascades: three ciphers in the order the name's last
// three letters give (A AES, T Twofish, S Serpent).
class Cascade : public StreamCipher
{
public:
    Cascade(KeySchedule schedule, const char *letters, int multiplier)
        : m_schedule(schedule)
        , m_letters(letters)
        , m_multiplier(multiplier)
    {
    }

    int subheaderSize() const override { return 48; }
    bool padded() const override { return true; }
    int tagSize() const override { return 48; }

    Opened open(const QByteArray &material, const QByteArray &subheaders,
                const std::function<bool()> &keepGoing) override
    {
        QByteArray second = masked(material, 1);
        QByteArray third = masked(material, 2);
        const QByteArray *materials[] = {&material, &second, &third};
        DerivedKey keys[3];
        QByteArray check(2, '\0');
        for (int i = 0; i < 3; ++i) {
            std::optional<DerivedKey> derived = deriveKey(cipher(i), m_schedule, m_multiplier, *materials[i],
                                                          salt(subheaders.mid(16 * i, 16)), keepGoing);
            if (!derived) {
                second.fill(0);
                third.fill(0);
                for (DerivedKey &key : keys) {
                    key.key.fill(0);
                    key.nonce.fill(0);
                }
                return Opened::Stopped;
            }
            keys[i] = *derived;
            derived->key.fill(0);
            derived->nonce.fill(0);
            check[0] = char(check.at(0) ^ keys[i].verifier.at(0));
            check[1] = char(check.at(1) ^ keys[i].verifier.at(1));
        }
        second.fill(0);
        third.fill(0);
        const bool right = check == verifier(subheaders.mid(32, 16));
        for (int i = 0; i < 3; ++i) {
            if (right)
                m_layers[i] = std::make_unique<EaxLayer>(cipher(i), keys[i]);
            keys[i].key.fill(0);
            keys[i].nonce.fill(0);
        }
        return right ? Opened::Yes : Opened::WrongPassword;
    }

    std::optional<QByteArray> seal(const QByteArray &material, const std::function<bool()> &keepGoing) override
    {
        QByteArray second = masked(material, 1);
        QByteArray third = masked(material, 2);
        const QByteArray *materials[] = {&material, &second, &third};
        QByteArray subheaders;
        QByteArray check(2, '\0');
        for (int i = 0; i < 3; ++i) {
            const QByteArray salt = newSalt();
            std::optional<DerivedKey> key = deriveKey(cipher(i), m_schedule, m_multiplier, *materials[i], salt, keepGoing);
            if (!key) {
                second.fill(0);
                third.fill(0);
                return std::nullopt;
            }
            m_layers[i] = std::make_unique<EaxLayer>(cipher(i), *key);
            check[0] = char(check.at(0) ^ key->verifier.at(0));
            check[1] = char(check.at(1) ^ key->verifier.at(1));
            key->key.fill(0);
            key->nonce.fill(0);
            subheaders += subheader(salt, i == 2 ? check : QByteArray(2, '\0'));
        }
        second.fill(0);
        third.fill(0);
        return subheaders;
    }

    void decrypt(QByteArray *data) override
    {
        // The last cipher's layer is the outermost.
        for (int i = 2; i >= 0; --i)
            m_layers[i]->decrypt(data);
    }

    void encrypt(QByteArray *data) override
    {
        for (int i = 0; i < 3; ++i)
            m_layers[i]->encrypt(data);
    }

    QByteArray tag() override
    {
        QByteArray tags;
        for (const std::unique_ptr<Layer> &layer : m_layers)
            tags += layer->tag();
        const auto hash = Botan::HashFunction::create_or_throw("SHA-3(384)");
        hash->update(bytes(tags), size_t(tags.size()));
        const std::vector<uint8_t> digest = hash->final_stdvec();
        return QByteArray(reinterpret_cast<const char *>(digest.data()), qsizetype(digest.size()));
    }

private:
    // The second and third ciphers' key material is the first's, masked
    // with its length, each byte's index and a letter of the name.
    QByteArray masked(const QByteArray &material, int which) const
    {
        const int length = int(material.size());
        QByteArray out = material;
        for (int i = 0; i < length; ++i) {
            const quint8 mask = which == 1 ? quint8(length + i) : quint8(length ^ i);
            out[i] = char(quint8(material.at(i)) ^ mask ^ quint8(m_letters[which]));
        }
        return out;
    }

    Cipher cipher(int i) const
    {
        switch (m_letters[i]) {
        case 'A': return Cipher::Aes;
        case 'T': return Cipher::Twofish;
        default: return Cipher::Serpent;
        }
    }

    KeySchedule m_schedule;
    const char *m_letters;
    int m_multiplier;
    std::unique_ptr<Layer> m_layers[3];
};

} // namespace

std::unique_ptr<StreamCipher> StreamCipher::create(quint8 code, int multiplier)
{
    switch (code) {
    case 0x30: return std::make_unique<SingleCipher>(Cipher::Aes, KeySchedule::Fcrypt128, true);
    case 0x31: return std::make_unique<SingleCipher>(Cipher::Aes, KeySchedule::Fcrypt128, false);
    case 0x32: return std::make_unique<SingleCipher>(Cipher::Twofish, KeySchedule::Fcrypt128, false);
    case 0x33: return std::make_unique<SingleCipher>(Cipher::Serpent, KeySchedule::Fcrypt128, false);
    case 0x41: return std::make_unique<SingleCipher>(Cipher::Aes, KeySchedule::Fcrypt256, false);
    case 0x42: return std::make_unique<SingleCipher>(Cipher::Twofish, KeySchedule::Fcrypt256, false);
    case 0x43: return std::make_unique<SingleCipher>(Cipher::Serpent, KeySchedule::Fcrypt256, false);
    case 0x44: return std::make_unique<Cascade>(KeySchedule::Pbkdf2, "ATS", multiplier);
    case 0x45: return std::make_unique<Cascade>(KeySchedule::Pbkdf2, "TSA", multiplier);
    case 0x46: return std::make_unique<Cascade>(KeySchedule::Pbkdf2, "SAT", multiplier);
    case 0x47: return std::make_unique<Cascade>(KeySchedule::Scrypt, "ATS", multiplier);
    case 0x48: return std::make_unique<Cascade>(KeySchedule::Scrypt, "TSA", multiplier);
    case 0x49: return std::make_unique<Cascade>(KeySchedule::Scrypt, "SAT", multiplier);
    case 0x4A: return std::make_unique<Cascade>(KeySchedule::Hybrid, "ATS", multiplier);
    case 0x4B: return std::make_unique<Cascade>(KeySchedule::Hybrid, "TSA", multiplier);
    case 0x4C: return std::make_unique<Cascade>(KeySchedule::Hybrid, "SAT", multiplier);
    default: return nullptr;
    }
}

} // namespace ceazip::pea
