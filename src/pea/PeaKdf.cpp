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

#include <botan/mac.h>
#include <botan/mem_ops.h>
#include <botan/pwdhash.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ceazip::pea {

namespace {

// TX256Key / TXKey: key, then HMAC key or EAX nonce, then the verifier.
DerivedKey split(const QByteArray &bytes, int keySize)
{
    return {bytes.left(keySize), bytes.mid(keySize, keySize), bytes.mid(2 * keySize, 2)};
}

// PBKDF2-HMAC (RFC 8018), written out rather than Botan's so it can stop
// between iterations; empty when keepGoing says to stop.
QByteArray pbkdf2(const std::string &hash, size_t iterations, const QByteArray &material, const QByteArray &salt,
                  int size, const std::function<bool()> &keepGoing)
{
    constexpr size_t kAskEvery = 4096;
    const auto mac = Botan::MessageAuthenticationCode::create_or_throw("HMAC(" + hash + ")");
    mac->set_key(reinterpret_cast<const uint8_t *>(material.constData()), size_t(material.size()));
    const size_t length = mac->output_length();
    std::vector<uint8_t> u(length);
    std::vector<uint8_t> t(length);
    QByteArray out;
    for (uint32_t block = 1; out.size() < size; ++block) {
        mac->update(reinterpret_cast<const uint8_t *>(salt.constData()), size_t(salt.size()));
        const uint8_t index[4] = {uint8_t(block >> 24), uint8_t(block >> 16), uint8_t(block >> 8), uint8_t(block)};
        mac->update(index, 4);
        mac->final(u.data());
        t = u;
        for (size_t i = 1; i < iterations; ++i) {
            if (i % kAskEvery == 0 && keepGoing && !keepGoing()) {
                Botan::secure_scrub_memory(u.data(), u.size());
                Botan::secure_scrub_memory(t.data(), t.size());
                out.fill(0);
                return {};
            }
            mac->update(u.data(), u.size());
            mac->final(u.data());
            for (size_t k = 0; k < length; ++k)
                t[k] ^= u[k];
        }
        out.append(reinterpret_cast<const char *>(t.data()),
                   qsizetype(std::min(length, size_t(size - out.size()))));
    }
    Botan::secure_scrub_memory(u.data(), u.size());
    Botan::secure_scrub_memory(t.data(), t.size());
    return out;
}

// Botan's scrypt does not stop midway, and at multipliers 5-7 takes some
// 13 s and 1 GiB: it runs on its own thread, and a stop is heard within a
// moment. A stopped one goes on with its own copies; at most two do, and
// the process waits for them as it ends, before Botan's own statics go.
struct ScryptWork
{
    QByteArray material;
    QByteArray salt;
    QByteArray out;
    std::exception_ptr error;
    std::atomic<bool> done{false};
    ~ScryptWork()
    {
        material.fill(0);
        out.fill(0);
    }
};

class StoppedScrypts
{
public:
    static StoppedScrypts &instance()
    {
        // Botan's statics made first, by a derivation too small to take
        // time: then they are destroyed after this, which joins.
        static const bool warmed = [] {
            uint8_t out[16];
            Botan::PasswordHashFamily::create_or_throw("Scrypt")
                ->from_params(2, 1, 1)
                ->derive_key(out, sizeof out, "w", 1, reinterpret_cast<const uint8_t *>("salt"), 4);
            return true;
        }();
        Q_UNUSED(warmed);
        static StoppedScrypts stopped;
        return stopped;
    }

    void add(std::thread thread, std::shared_ptr<ScryptWork> work)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_running.push_back({std::move(thread), std::move(work)});
    }

    int running()
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        // The ended ones joined.
        for (auto it = m_running.begin(); it != m_running.end();) {
            if (it->work->done) {
                it->thread.join();
                it = m_running.erase(it);
            } else {
                ++it;
            }
        }
        return int(m_running.size());
    }

    ~StoppedScrypts()
    {
        for (Running &stopped : m_running)
            stopped.thread.join();
    }

private:
    struct Running
    {
        std::thread thread;
        std::shared_ptr<ScryptWork> work;
    };
    std::mutex m_mutex;
    std::vector<Running> m_running;
};

QByteArray scrypt(size_t n, size_t r, size_t p, const QByteArray &material, const QByteArray &salt, int size,
                  const std::function<bool()> &keepGoing)
{
    StoppedScrypts &stopped = StoppedScrypts::instance();
    // At most two stopped ones go on: a third waits for one to end.
    while (stopped.running() >= 2) {
        if (keepGoing && !keepGoing())
            return {};
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (keepGoing && !keepGoing())
        return {};
    auto work = std::make_shared<ScryptWork>();
    work->material = material;
    work->material.detach();
    work->salt = salt;
    work->out = QByteArray(size, Qt::Uninitialized);
    std::thread thread([work, n, r, p]() {
        try {
            Botan::PasswordHashFamily::create_or_throw("Scrypt")
                ->from_params(n, r, p)
                ->derive_key(reinterpret_cast<uint8_t *>(work->out.data()), size_t(work->out.size()),
                             work->material.constData(), size_t(work->material.size()),
                             reinterpret_cast<const uint8_t *>(work->salt.constData()), size_t(work->salt.size()));
        } catch (...) {
            work->error = std::current_exception();
        }
        work->done = true;
    });
    while (!work->done) {
        if (keepGoing && !keepGoing()) {
            stopped.add(std::move(thread), work);
            return {};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    thread.join();
    if (work->error)
        std::rethrow_exception(work->error);
    QByteArray out = work->out;
    out.detach();
    return out;
}

std::optional<DerivedKey> finish(QByteArray *bytes, int keySize)
{
    if (bytes->isEmpty())
        return std::nullopt; // Stopped.
    DerivedKey key = split(*bytes, keySize);
    bytes->fill(0);
    return key;
}

} // namespace

int scryptThreadsRunning()
{
    return StoppedScrypts::instance().running();
}

std::optional<DerivedKey> deriveKey(Cipher cipher, KeySchedule schedule, int multiplier,
                                    const QByteArray &material, const QByteArray &salt,
                                    const std::function<bool()> &keepGoing)
{
    constexpr int kSize256 = 32 + 32 + 2;
    QByteArray bytes;
    switch (schedule) {
    case KeySchedule::Fcrypt128: // KeyIterations = 1000, SHA1.
        bytes = pbkdf2("SHA-1", 1000, material, salt, 16 + 16 + 2, keepGoing);
        return finish(&bytes, 16);
    case KeySchedule::Fcrypt256: // KeyIterations = 1000, Whirlpool.
        bytes = pbkdf2("Whirlpool", 1000, material, salt, kSize256, keepGoing);
        return finish(&bytes, 32);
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
    switch (cipher) {
    case Cipher::Aes: // fcaes256
        bytes = schedule == KeySchedule::Pbkdf2
                    ? pbkdf2("Whirlpool", m * 100000 + 25000, material, salt, kSize256, keepGoing)
                    : scrypt(memory, 8, parallel, material, salt, kSize256, keepGoing);
        break;
    case Cipher::Twofish: // fctf256
        if (schedule == KeySchedule::Pbkdf2)
            bytes = pbkdf2("SHA-512", m * 100000 + 50000, material, salt, kSize256, keepGoing);
        else if (schedule == KeySchedule::Hybrid)
            bytes = scrypt(memory / 2, 16, parallel, material, salt, kSize256, keepGoing);
        else
            bytes = scrypt(memory, 8, parallel, material, salt, kSize256, keepGoing);
        break;
    case Cipher::Serpent: { // fcsp256
        size_t iterations = m * 100000 + 75000;
        if (schedule == KeySchedule::Hybrid) {
            static constexpr size_t kHybrid[] = {75000, 275000, 575000, 1075000, 2075000, 5075000, 10075000,
                                                 25075000};
            iterations = multiplier >= 1 && multiplier <= 7 ? kHybrid[multiplier] : 75000;
        }
        bytes = schedule == KeySchedule::Scrypt ? scrypt(memory, 8, parallel, material, salt, kSize256, keepGoing)
                                                : pbkdf2("SHA-3(512)", iterations, material, salt, kSize256, keepGoing);
        break;
    }
    }
    return finish(&bytes, 32);
}

} // namespace ceazip::pea
