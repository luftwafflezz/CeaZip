// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: writes PEA archives
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (pea_procedure, expand_inputlist, write2chunks, compress_file, nocompress_file, write_obj_check, write_eoa, write_auth, write_volume_check) and pea_utils.pas (pea_archive_hdr, pea_stream_hdr, get_OS, get_CPUe)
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

#include "pea/PeaWriter.h"

#include "pea/PeaCipher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSysInfo>
#include <QtEndian>

#include <dirent.h>
#include <zlib.h>

#include <memory>
#include <optional>

namespace ceazip::pea {

namespace {

constexpr quint8 kFormatVersion = 1; // PEA_FILEFORMAT_VER
constexpr quint8 kFormatRevision = 6; // PEA_FILEFORMAT_REV
constexpr qint64 kBufferSize = 1048576; // WBUFSIZE
constexpr qint64 kChunk = 65536; // Stored data is read this much at a time.
constexpr qint64 kKeyfileSize = 2048;

QString tr(const char *text)
{
    return QCoreApplication::translate("ceazip::pea::PeaWriter", text);
}

struct Encryption
{
    const char *name;
    quint8 code;
};

constexpr Encryption kEncryptions[] = {
    {"EAX", 0x31},    {"TF", 0x32},     {"SP", 0x33},     {"HMAC", 0x30},   {"EAX256", 0x41}, {"TF256", 0x42},
    {"SP256", 0x43},  {"TRIATS", 0x44}, {"TRITSA", 0x45}, {"TRISAT", 0x46}, {"SRIATS", 0x47}, {"SRITSA", 0x48},
    {"SRISAT", 0x49}, {"HRIATS", 0x4A}, {"HRITSA", 0x4B}, {"HRISAT", 0x4C},
};

template <typename T>
QByteArray littleEndian(T value)
{
    QByteArray bytes(int(sizeof(T)), Qt::Uninitialized);
    qToLittleEndian(value, bytes.data());
    return bytes;
}

// get_OS: Linux.
constexpr quint8 kSystem = 0x33;

// get_CPUe: the CPU, big-endian ones with the top bit set.
quint8 cpuCode()
{
    const QString arch = QSysInfo::buildCpuArchitecture();
    quint8 code = QSysInfo::WordSize == 64 ? 0x02 : 0x01;
    if (arch == QStringLiteral("x86_64"))
        code = 0x21;
    else if (arch == QStringLiteral("i386"))
        code = 0x13;
    else if (arch.startsWith(QStringLiteral("power")))
        code = 0x36;
    else if (arch.startsWith(QStringLiteral("sparc")))
        code = 0x34;
    if (QSysInfo::ByteOrder == QSysInfo::BigEndian)
        code |= 0x80;
    return code;
}

// One object to store: expand_inputlist's lists.
struct Input
{
    QString path; // Absolute; folders end with '/'.
    bool folder = false;
    qint64 size = 0;
};

// Free Pascal's FileGetAttr on Linux (LinuxToWinAttr): archive, folder,
// hidden for names starting with '.', read-only without the owner's write.
quint32 attributes(const QFileInfo &info)
{
    quint32 bits = 0x20;
    if (info.isDir())
        bits |= 0x10;
    if (info.fileName().startsWith(QLatin1Char('.')))
        bits |= 0x02;
    if (!(info.permissions() & QFileDevice::WriteOwner))
        bits |= 0x01;
    return bits;
}

quint32 unixTime(const QFileInfo &info)
{
    const qint64 seconds = info.lastModified().toSecsSinceEpoch();
    return quint32(std::clamp<qint64>(seconds, 0, 0xFFFFFFFF));
}

// The volumes being written: write2chunks and write_volume_check.
class VolumeWriter
{
public:
    VolumeWriter(const PeaWriteOptions &options, PeaWriteResult *result)
        : m_options(options)
        , m_result(result)
        , m_split(options.volumeSize > 0)
    {
        const int tag = tagSize(options.volumeAlgorithm);
        // At least 10 bytes of data per volume (the archive header).
        m_dataSize = m_split ? std::max<qint64>(options.volumeSize, tag + 10) - tag
                             : std::numeric_limits<qint64>::max();
    }

    ~VolumeWriter()
    {
        if (m_file.isOpen())
            m_file.close();
    }

    QString name(int number) const
    {
        return m_split ? m_options.archive + QStringLiteral(".%1.pea").arg(number, 6, 10, QLatin1Char('0'))
                       : m_options.archive + QStringLiteral(".pea");
    }

    bool write(const QByteArray &data)
    {
        qint64 at = 0;
        while (at < data.size()) {
            // A full volume is closed when more comes, so the last one
            // holds the last tag (no volume with the tag alone).
            if (m_file.isOpen() && m_used == m_dataSize && !closeVolume())
                return false;
            if (!m_file.isOpen() && !open())
                return false;
            const qint64 piece = std::min<qint64>(data.size() - at, m_dataSize - m_used);
            if (m_file.write(data.constData() + at, piece) != piece)
                return fail();
            if (m_check)
                m_check->update(data.constData() + at, piece);
            m_used += piece;
            at += piece;
        }
        return true;
    }

    // After the stream tag: the last volume's tag.
    bool finish()
    {
        if (!m_file.isOpen() && !open())
            return false;
        return closeVolume();
    }

    // Removes every volume written (failure or stop).
    void removeAll()
    {
        if (m_file.isOpen())
            m_file.close();
        for (const QString &volume : std::as_const(m_written))
            QFile::remove(volume);
        m_written.clear();
    }

    QStringList written() const { return m_written; }

private:
    bool open()
    {
        const QString path = name(int(m_written.size()) + 1);
        if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) {
            m_result->error = tr("%1 exists already.").arg(path);
            return false;
        }
        m_file.setFileName(path);
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            m_result->error = tr("%1 could not be created.").arg(path);
            return false;
        }
        m_written << path;
        m_used = 0;
        if (m_options.volumeAlgorithm != Algorithm::None)
            m_check = std::make_unique<Checksum>(m_options.volumeAlgorithm);
        return true;
    }

    bool closeVolume()
    {
        if (m_check) {
            const QByteArray tag = m_check->final();
            m_check.reset();
            if (m_file.write(tag) != tag.size())
                return fail();
        }
        if (!m_file.flush())
            return fail();
        m_file.close();
        return true;
    }

    bool fail()
    {
        m_result->error = tr("%1 could not be written.").arg(m_file.fileName());
        return false;
    }

    const PeaWriteOptions &m_options;
    PeaWriteResult *m_result;
    bool m_split;
    qint64 m_dataSize;
    qint64 m_used = 0;
    QFile m_file;
    std::unique_ptr<Checksum> m_check;
    QStringList m_written;
};

class Writer
{
public:
    Writer(const PeaWriteOptions &options, PeaWriteResult *result)
        : m_options(options)
        , m_result(result)
        , m_volumes(options, result)
    {
    }

    void run()
    {
        if (!validate())
            return;
        const QList<Input> inputs = expand();
        if (inputs.isEmpty()) {
            m_result->error = tr("No input could be read.");
            return;
        }
        for (const Input &input : inputs)
            m_total += input.size;
        if (!writeArchive(inputs)) {
            m_volumes.removeAll();
            return;
        }
        m_result->volumes = m_volumes.written();
    }

private:
    bool validate()
    {
        if (m_options.compression < 0 || m_options.compression > 3) {
            m_result->error = tr("The compression is unknown.");
            return false;
        }
        if (m_options.encryption.isEmpty())
            return true;
        for (const Encryption &encryption : kEncryptions) {
            if (m_options.encryption.compare(QLatin1String(encryption.name), Qt::CaseInsensitive) == 0)
                m_encryptionCode = encryption.code;
        }
        if (m_encryptionCode == 0) {
            m_result->error = tr("%1 is not an encryption PEA has.").arg(m_options.encryption);
            return false;
        }
        // A byte: PeaZip offers 0-7 for scrypt and hybrid cascades, up to
        // 250 for PBKDF2 ones.
        if (m_options.multiplier < 0 || m_options.multiplier > 255) {
            m_result->error = tr("The iteration multiplier must be 0 to 255.");
            return false;
        }
        if (m_options.password.isEmpty()) {
            m_result->error = tr("Encryption needs a password.");
            return false;
        }
        return true;
    }

    // expand_inputlist: each folder, then what it holds, by name.
    QList<Input> expand()
    {
        QList<Input> inputs;
        for (const QString &given : m_options.inputs) {
            const QFileInfo info(given);
            const QString path = QDir::cleanPath(info.absoluteFilePath());
            if (info.isDir() && !info.isSymLink() && listable(info))
                addFolder(path, &inputs);
            else if (info.isFile() && info.isReadable())
                inputs << Input{path, false, info.size()};
            else
                m_result->skipped << given;
        }
        return inputs;
    }

    // A folder that cannot be listed would be stored empty, as if that
    // were all it held: it is skipped instead.
    static bool listable(const QFileInfo &folder) { return folder.isReadable() && folder.isExecutable(); }

    // Names in folder that Qt cannot give back as they are (not UTF-8):
    // Qt's listing leaves them out, so they are found here to be reported.
    static QStringList undecodableNames(const QString &folder)
    {
        QStringList names;
        DIR *dir = ::opendir(QFile::encodeName(folder).constData());
        if (!dir)
            return names;
        while (const dirent *entry = ::readdir(dir)) {
            const QByteArray raw(entry->d_name);
            if (raw != "." && raw != ".." && QFile::encodeName(QFile::decodeName(raw)) != raw)
                names << folder + QLatin1Char('/') + QFile::decodeName(raw);
        }
        ::closedir(dir);
        return names;
    }

    void addFolder(const QString &path, QList<Input> *inputs)
    {
        inputs->append(Input{path + QLatin1Char('/'), true, 0});
        m_result->skipped << undecodableNames(path);
        const QFileInfoList entries =
            QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                                     QDir::Name);
        for (const QFileInfo &entry : entries) {
            // Links to folders are not followed (they may loop); devices,
            // pipes and sockets are not files to store.
            if (entry.isDir() && !entry.isSymLink() && listable(entry))
                addFolder(entry.absoluteFilePath(), inputs);
            else if (entry.isFile() && entry.isReadable())
                inputs->append(Input{entry.absoluteFilePath(), false, entry.size()});
            else
                m_result->skipped << entry.absoluteFilePath();
        }
    }

    bool progress()
    {
        if (!m_options.progress || m_options.progress(m_done, m_total))
            return true;
        m_result->stopped = true;
        m_result->error = tr("Stopped.");
        return false;
    }

    // Stream bytes after the headers: checked and encrypted as stored.
    bool writeStream(QByteArray data)
    {
        if (m_cipher)
            m_cipher->encrypt(&data);
        else if (m_stream)
            m_stream->update(data);
        return m_volumes.write(data);
    }

    bool writeArchive(const QList<Input> &inputs)
    {
        if (!progress())
            return false;
        // pea_archive_hdr, pea_stream_hdr
        QByteArray header;
        header += char(0xEA);
        header += char(kFormatVersion);
        header += char(kFormatRevision);
        header += char(m_options.volumeAlgorithm);
        header += '\0';
        header += char(kSystem);
        header += char(0x30); // Unix time.
        header += char(0x01); // The system's own names (UTF-8).
        header += char(cpuCode());
        header += char(m_encryptionCode >= 0x44 ? m_options.multiplier : 0);
        header += QByteArray("\0\0POD\0", 6);
        header += char(m_options.compression);
        header += '\0';
        header += char(m_encryptionCode != 0 ? m_encryptionCode : quint8(m_options.streamAlgorithm));
        header += char(m_options.objectAlgorithm);
        if (!m_volumes.write(header))
            return false;

        if (m_encryptionCode != 0) {
            if (!seal(header))
                return false;
        } else if (m_options.streamAlgorithm != Algorithm::None) {
            m_stream = std::make_unique<Checksum>(m_options.streamAlgorithm);
            m_stream->update(header);
        }
        if (m_options.compression != 0 && !writeStream(littleEndian(quint32(kBufferSize))))
            return false;

        for (const Input &input : inputs) {
            if (!progress() || !writeObject(input))
                return false;
        }
        // write_eoa, write_auth
        if (!writeStream(QByteArray("\0\0EOA\0", 6)))
            return false;
        const QByteArray tag = m_cipher ? m_cipher->tag() : m_stream ? m_stream->final() : QByteArray();
        if (!m_volumes.write(tag) || !m_volumes.finish())
            return false;
        return progress();
    }

    // init_control_algo for encryption: the subheaders, then a cascade's
    // padding (1-128 encrypted random bytes hiding the exact size).
    bool seal(const QByteArray &header)
    {
        QByteArray material = m_options.password + header + QByteArray(2, '\0');
        if (!m_options.keyfile.isEmpty()) {
            QFile keyfile(m_options.keyfile);
            if (!keyfile.open(QIODevice::ReadOnly)) {
                material.fill(0);
                m_result->error = tr("The keyfile %1 could not be read.").arg(m_options.keyfile);
                return false;
            }
            material += keyfile.read(kKeyfileSize);
        }
        m_cipher = StreamCipher::create(m_encryptionCode, m_options.multiplier);
        // pea masks a cascade's key material with its length into bytes,
        // and stops with a range error past 128: not made, then.
        if (m_cipher->padded() && material.size() > 128) {
            material.fill(0);
            m_result->error = tr("PeaZip cannot open a %1 archive with a password and keyfile this long (over 128 "
                                 "bytes with its header): use EAX256, or a shorter password without a keyfile.")
                                  .arg(m_options.encryption);
            return false;
        }
        std::optional<QByteArray> subheaders;
        try {
            subheaders = m_cipher->seal(material, [this] { return progress(); });
        } catch (const std::exception &e) {
            material.fill(0);
            m_result->error = tr("The keys could not be made: %1").arg(QString::fromLocal8Bit(e.what()));
            return false;
        }
        material.fill(0);
        if (!subheaders)
            return false; // Stopped.
        if (!m_volumes.write(*subheaders))
            return false;
        if (m_cipher->padded()) {
            const quint8 size = quint8(QRandomGenerator::system()->bounded(128));
            QByteArray padding(1 + size, Qt::Uninitialized);
            padding[0] = char(size);
            for (int i = 1; i < padding.size(); ++i)
                padding[i] = char(QRandomGenerator::system()->bounded(256));
            if (!writeStream(padding))
                return false;
        }
        return true;
    }

    bool writeObject(const Input &input)
    {
        const QFileInfo info(input.path);
        QFile file(input.folder ? QString() : input.path);
        // check_in: a file that cannot be opened now is skipped.
        if (!input.folder && !file.open(QIODevice::ReadOnly)) {
            m_result->skipped << input.path;
            m_done += input.size;
            return true;
        }
        const QByteArray name = QFile::encodeName(input.path);
        if (name.size() > 0xFFFF) {
            m_result->error = tr("%1 has too long a name.").arg(input.path);
            return false;
        }
        std::unique_ptr<Checksum> object;
        if (m_options.objectAlgorithm != Algorithm::None)
            object = std::make_unique<Checksum>(m_options.objectAlgorithm);
        QByteArray fields = littleEndian(quint16(name.size())) + name + littleEndian(unixTime(info))
                            + littleEndian(attributes(info));
        if (!input.folder)
            fields += littleEndian(quint64(input.size));
        if (object)
            object->update(fields);
        if (!writeStream(fields))
            return false;
        if (!input.folder && input.size > 0) {
            const bool written = m_options.compression != 0 ? writeCompressed(input, file, object.get())
                                                            : writeStored(input, file, object.get());
            if (!written)
                return false;
        }
        // write_obj_check
        if (object && !writeStream(object->final()))
            return false;
        ++m_result->objects;
        return true;
    }

    // Exactly size bytes; a file that shrank while being read is an error.
    bool readExactly(QFile &file, const Input &input, qint64 size, QByteArray *data)
    {
        *data = file.read(size);
        if (data->size() == size)
            return true;
        m_result->error = tr("%1 could not be read, or changed while being read.").arg(input.path);
        return false;
    }

    bool writeStored(const Input &input, QFile &file, Checksum *object)
    {
        QByteArray chunk;
        for (qint64 left = input.size; left > 0;) {
            const qint64 piece = std::min(left, kChunk);
            if (!readExactly(file, input, piece, &chunk))
                return false;
            if (object)
                object->update(chunk);
            if (!writeStream(chunk))
                return false;
            left -= piece;
            m_done += piece;
            if (left > 0 && (input.size - left) % kBufferSize < kChunk && !progress())
                return false;
        }
        return true;
    }

    // compress_file: each 1 MiB block as compsize, then the block; zlib's
    // when smaller, else stored as is. Then the last block's own size.
    bool writeCompressed(const Input &input, QFile &file, Checksum *object)
    {
        static constexpr int kLevels[] = {0, 3, 6, 9};
        QByteArray block;
        QByteArray packed;
        qint64 last = 0;
        for (qint64 left = input.size; left > 0;) {
            const qint64 size = std::min(left, kBufferSize);
            if (!readExactly(file, input, size, &block))
                return false;
            uLongf packedSize = compressBound(uLong(size));
            packed.resize(qsizetype(packedSize));
            const int status = compress2(reinterpret_cast<Bytef *>(packed.data()), &packedSize,
                                         reinterpret_cast<const Bytef *>(block.constData()), uLong(size),
                                         kLevels[m_options.compression]);
            const bool stored = status != Z_OK || qint64(packedSize) >= size;
            const quint32 compsize = stored ? quint32(size) : quint32(packedSize);
            const QByteArray field = littleEndian(compsize);
            if (object) {
                object->update(field);
                object->update(block);
            }
            if (!writeStream(field + (stored ? block : packed.left(qsizetype(packedSize)))))
                return false;
            left -= size;
            m_done += size;
            last = size;
            if (left > 0 && !progress())
                return false;
        }
        const QByteArray field = littleEndian(quint32(last));
        if (object)
            object->update(field);
        return writeStream(field);
    }

    const PeaWriteOptions &m_options;
    PeaWriteResult *m_result;
    VolumeWriter m_volumes;
    quint8 m_encryptionCode = 0;
    std::unique_ptr<StreamCipher> m_cipher;
    std::unique_ptr<Checksum> m_stream;
    qint64 m_done = 0;
    qint64 m_total = 0;
};

} // namespace

QStringList peaEncryptions()
{
    QStringList names;
    for (const Encryption &encryption : kEncryptions)
        names << QString::fromLatin1(encryption.name);
    return names;
}

PeaWriteResult writePea(const PeaWriteOptions &options)
{
    PeaWriteResult result;
    Writer(options, &result).run();
    if (!result.ok())
        result.volumes.clear();
    return result;
}

bool peaCascadeFits(qint64 passwordBytes, qint64 keyfileBytes)
{
    return passwordBytes + 22 + std::min<qint64>(keyfileBytes, kKeyfileSize) <= 128;
}

} // namespace ceazip::pea
