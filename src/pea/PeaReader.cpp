// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: reads PEA archives: lists, tests and extracts them
//
// Translated to C++/Qt 6 from PeaZip's pea.pas (unpea, extract2dir, check_obj, check_volume) and pea_utils.pas (pea_parse_archive_header, pea_parse_stream_header)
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
#include "pea/PeaReader.h"

#include "pea/PeaCipher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QtEndian>

#include <zlib.h>

#include <memory>

namespace ceazip::pea {

namespace {

constexpr int kFormatVersion = 1; // PEA_FILEFORMAT_VER
constexpr int kFormatRevision = 6; // PEA_FILEFORMAT_REV
constexpr qint64 kBufferSize = 1048576; // WBUFSIZE: compression blocks
constexpr qint64 kChunk = 65536; // Stored data is read this much at a time.
constexpr quint32 kFolderAttribute = 0x10; // faDirectory
constexpr qint64 kKeyfileSize = 2048; // use_keyfile: what counts of a keyfile

QString tr(const char *text)
{
    return QCoreApplication::translate("PeaReader", text);
}

// Encrypted stream algorithms (pea_parse_stream_header), for step 6b.
QString encryptionName(quint8 code)
{
    switch (code) {
    case 0x30: return QStringLiteral("HMAC");
    case 0x31: return QStringLiteral("EAX");
    case 0x32: return QStringLiteral("TF");
    case 0x33: return QStringLiteral("SP");
    case 0x41: return QStringLiteral("EAX256");
    case 0x42: return QStringLiteral("TF256");
    case 0x43: return QStringLiteral("SP256");
    case 0x44: return QStringLiteral("TRIATS");
    case 0x45: return QStringLiteral("TRITSA");
    case 0x46: return QStringLiteral("TRISAT");
    case 0x47: return QStringLiteral("SRIATS");
    case 0x48: return QStringLiteral("SRITSA");
    case 0x49: return QStringLiteral("SRISAT");
    case 0x4A: return QStringLiteral("HRIATS");
    case 0x4B: return QStringLiteral("HRITSA");
    case 0x4C: return QStringLiteral("HRISAT");
    default: return {};
    }
}

template <typename T>
T littleEndian(const QByteArray &bytes, qsizetype at = 0)
{
    return qFromLittleEndian<T>(bytes.constData() + at);
}

// name.000001.pea's base ("name") and suffix (".pea"), or false.
bool splitVolumeName(const QString &archive, QString *base, QString *suffix)
{
    static const QRegularExpression pattern(QStringLiteral("^(.*)\\.000001(\\.pea)$"),
                                            QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = pattern.match(archive);
    if (!match.hasMatch())
        return false;
    *base = match.captured(1);
    *suffix = match.captured(2);
    return true;
}

QString volumeName(const QString &base, const QString &suffix, int number)
{
    return QStringLiteral("%1.%2%3").arg(base).arg(number, 6, 10, QLatin1Char('0')).arg(suffix);
}

// The volumes as one byte stream, each volume's tag checked at its end
// (read_from_chunks, check_volume).
class Volumes
{
public:
    Volumes(const QString &archive, Algorithm algorithm, bool check, PeaResult *result)
        : m_files(peaVolumes(archive))
        , m_algorithm(algorithm)
        , m_tagSize(tagSize(algorithm))
        , m_check(check && algorithm != Algorithm::None)
        , m_result(result)
    {
        m_split = splitVolumeName(archive, &m_base, &m_suffix);
        for (const QString &file : m_files)
            m_total += QFileInfo(file).size();
    }

    qint64 done() const { return m_done; }
    qint64 total() const { return m_total; }

    // Exactly size bytes of the stream, or false with the reason in error.
    bool read(char *out, qint64 size)
    {
        while (size > 0) {
            if (m_left == 0 && !nextVolume())
                return false;
            const qint64 piece = std::min(size, m_left);
            if (m_file.read(out, piece) != piece) {
                m_result->error = tr("%1 could not be read.").arg(m_file.fileName());
                return false;
            }
            if (m_sum)
                m_sum->update(out, piece);
            m_left -= piece;
            m_done += piece;
            out += piece;
            size -= piece;
        }
        return true;
    }

    bool read(QByteArray *out, qint64 size)
    {
        out->resize(size);
        return read(out->data(), size);
    }

    // After the stream's last byte: the volume must end here.
    bool finish()
    {
        if (m_left != 0) {
            m_result->error = tr("%1 has data after the end of the archive.").arg(m_file.fileName());
            return false;
        }
        return closeVolume();
    }

private:
    bool nextVolume()
    {
        if (m_index >= 0 && !closeVolume())
            return false;
        ++m_index;
        if (m_index >= m_files.size()) {
            m_result->error = m_split ? tr("%1 is missing.").arg(volumeName(m_base, m_suffix, m_index + 1))
                                      : tr("The archive ends too soon: it is cut or damaged.");
            return false;
        }
        m_file.setFileName(m_files.at(m_index));
        if (!m_file.open(QIODevice::ReadOnly)) {
            m_result->error = tr("%1 could not be opened.").arg(m_file.fileName());
            return false;
        }
        m_left = m_file.size() - m_tagSize;
        if (m_left <= 0) {
            m_result->error = tr("%1 is too small to be a volume.").arg(m_file.fileName());
            return false;
        }
        if (m_check)
            m_sum = std::make_unique<Checksum>(m_algorithm);
        return true;
    }

    bool closeVolume()
    {
        const QByteArray tag = m_file.read(m_tagSize);
        m_done += tag.size();
        m_file.close();
        if (tag.size() != m_tagSize) {
            m_result->error = tr("%1 could not be read.").arg(m_files.at(m_index));
            return false;
        }
        if (m_sum) {
            m_result->volumesOk << (m_sum->final() == tag);
            m_sum.reset();
        } else {
            m_result->volumesOk << std::nullopt;
        }
        return true;
    }

    QStringList m_files;
    QString m_base;
    QString m_suffix;
    bool m_split = false;
    Algorithm m_algorithm;
    int m_tagSize;
    bool m_check;
    PeaResult *m_result;
    int m_index = -1;
    QFile m_file;
    qint64 m_left = 0;
    qint64 m_done = 0;
    qint64 m_total = 0;
    std::unique_ptr<Checksum> m_sum;
};

// Updates the stream and object checksums together (update_control_algo,
// update_obj_control_algo).
struct Sums
{
    Checksum *stream = nullptr;
    Checksum *object = nullptr;

    void both(const char *data, qint64 size) const
    {
        if (stream)
            stream->update(data, size);
        if (object)
            object->update(data, size);
    }
    void both(const QByteArray &data) const { both(data.constData(), data.size()); }
};

// Where objects go, relative to the first object's folder (extract2dir).
class PathMapper
{
public:
    // The relative path, or empty when the name is not safe.
    QString map(const QString &stored, bool folder)
    {
        // The system would stop at NUL and write an earlier name again.
        if (stored.contains(QChar(0)))
            return {};
        QString name = stored;
        // Made on Windows: "C:\dir\file" or "\\server\share\file".
        static const QRegularExpression windows(QStringLiteral("^([A-Za-z]:[\\\\/]|\\\\\\\\)"));
        if (windows.match(name).hasMatch())
            name = QLatin1Char('/') + QString(name).replace(QLatin1Char('\\'), QLatin1Char('/'));
        // Only absolute names, without "." or "..": PeaZip's rule too.
        if (!name.startsWith(QLatin1Char('/')))
            return {};
        QStringList parts = name.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.isEmpty())
            return {};
        for (const QString &part : parts) {
            if (part == QStringLiteral(".") || part == QStringLiteral(".."))
                return {};
        }
        const QString leaf = parts.takeLast();
        const QString parent = QLatin1Char('/') + parts.join(QLatin1Char('/'))
                               + (parts.isEmpty() ? QString() : QStringLiteral("/"));
        const QString full = parent + leaf;
        QString mapped;
        if (folder) {
            // Inside the last folder given at the top: below it. Else (no
            // folder yet, as after a file) a new top (PeaZip's
            // AnsiContainsStr(fnpath, '') is false).
            if (!m_base.isEmpty() && parent.startsWith(m_base)) {
                mapped = full.mid(m_subroot.size());
            } else {
                m_subroot = parent;
                m_base = full + QLatin1Char('/');
                mapped = leaf;
            }
        } else if (m_subroot.isEmpty()) {
            m_subroot = parent;
            mapped = leaf;
        } else {
            mapped = parent.startsWith(m_subroot) ? full.mid(m_subroot.size()) : leaf;
        }
        // Whatever the above gives, it stays inside the output folder.
        if (mapped.startsWith(QLatin1Char('/')))
            return {};
        for (const QString &part : mapped.split(QLatin1Char('/'))) {
            if (part.isEmpty() || part == QStringLiteral(".") || part == QStringLiteral(".."))
                return {};
        }
        return mapped;
    }

private:
    QString m_subroot; // subroot
    QString m_base; // basedir
};

QString decodeName(const QByteArray &bytes)
{
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString name = utf8.decode(bytes);
    return utf8.hasError() ? QString::fromLatin1(bytes) : name;
}

QDateTime decodeTime(quint32 value, quint8 encoding)
{
    if (encoding == 0x30) // Unix
        return QDateTime::fromSecsSinceEpoch(qint64(value));
    if (encoding == 0x10) { // Windows: DOS date and time, local
        const quint32 date = value >> 16;
        const quint32 time = value & 0xFFFF;
        return QDateTime(QDate(int(1980 + (date >> 9)), int((date >> 5) & 15), int(date & 31)),
                         QTime(int(time >> 11), int((time >> 5) & 63), int((time & 31) * 2)));
    }
    return {};
}

// A free name for a file in its folder: "a.txt", then "a - 1.txt"...
QString freePath(const QString &folder, const QString &path)
{
    if (!QFileInfo::exists(QDir(folder).filePath(path)))
        return path;
    const QFileInfo info(path);
    const QString dir = info.path() == QStringLiteral(".") ? QString() : info.path() + QLatin1Char('/');
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    const QString stem = info.suffix().isEmpty() ? info.fileName()
                                                 : info.fileName().chopped(suffix.size());
    for (int n = 1;; ++n) {
        const QString candidate = dir + stem + QStringLiteral(" - %1").arg(n) + suffix;
        if (!QFileInfo::exists(QDir(folder).filePath(candidate)))
            return candidate;
    }
}

class Reader
{
public:
    Reader(const QString &archive, const PeaOptions &options, PeaResult *result)
        : m_archive(archive)
        , m_options(options)
        , m_result(result)
        , m_check(options.mode != PeaMode::List)
        , m_extract(options.mode == PeaMode::Extract)
    {
    }

    void run()
    {
        QByteArray header;
        {
            QFile first(m_archive);
            if (!first.open(QIODevice::ReadOnly)) {
                m_result->error = tr("%1 could not be opened.").arg(m_archive);
                return;
            }
            header = first.read(10);
        }
        // pea_parse_archive_header
        if (header.size() < 10 || quint8(header.at(0)) != 0xEA) {
            m_result->error = tr("%1 is not a PEA archive.").arg(QFileInfo(m_archive).fileName());
            return;
        }
        const int version = quint8(header.at(1));
        const int revision = quint8(header.at(2));
        if (version > kFormatVersion || (version == kFormatVersion && revision > kFormatRevision)) {
            m_result->error = tr("PEA format %1.%2 is newer than this CeaZip reads (%3.%4).")
                                  .arg(version).arg(revision).arg(kFormatVersion).arg(kFormatRevision);
            return;
        }
        const std::optional<Algorithm> volumeAlgorithm = algorithmFromCode(quint8(header.at(3)));
        if (!volumeAlgorithm) {
            m_result->error = tr("The volume check algorithm is unknown.");
            return;
        }
        m_result->info.volumeAlgorithm = *volumeAlgorithm;
        m_timeEncoding = quint8(header.at(6));

        m_volumes = std::make_unique<Volumes>(m_archive, *volumeAlgorithm, m_check, m_result);
        if (!progress())
            return;
        QByteArray headers;
        if (!m_volumes->read(&headers, 20))
            return;
        if (!parseStreamHeader(headers.mid(10)))
            return;
        if (m_result->info.encrypted && !openCipher(headers, quint8(header.at(9))))
            return;
        std::unique_ptr<Checksum> stream;
        if (m_check && m_result->info.streamAlgorithm != Algorithm::None)
            stream = std::make_unique<Checksum>(m_result->info.streamAlgorithm);
        m_sums.stream = stream.get();
        m_sums.both(headers);
        if (m_result->info.compression != 0) {
            QByteArray size;
            if (!readStream(&size, 4))
                return;
            m_sums.both(size);
            if (littleEndian<quint32>(size) != kBufferSize) {
                m_result->error = tr("The compression buffer size is wrong: the archive is damaged.");
                return;
            }
        }
        while (true) {
            if (!progress())
                return;
            QByteArray nameSize;
            if (!readStream(&nameSize, 2))
                return;
            std::unique_ptr<Checksum> object;
            if (m_check && m_result->info.objectAlgorithm != Algorithm::None)
                object = std::make_unique<Checksum>(m_result->info.objectAlgorithm);
            m_sums.object = object.get();
            m_sums.both(nameSize);
            const quint16 size = littleEndian<quint16>(nameSize);
            if (size == 0) {
                m_sums.object = nullptr;
                finishStream(stream.get());
                return;
            }
            if (!readObject(size, object.get()))
                return;
        }
    }

private:
    bool progress()
    {
        if (!m_options.progress || m_options.progress(m_volumes ? m_volumes->done() : 0,
                                                      m_volumes ? m_volumes->total() : 0))
            return true;
        m_result->stopped = true;
        m_result->error = tr("Stopped.");
        return false;
    }

    bool parseStreamHeader(const QByteArray &header)
    {
        // pea_parse_stream_header
        if (!header.startsWith(QByteArray("\0\0POD\0", 6))) {
            m_result->error = tr("%1 is not a PEA archive.").arg(QFileInfo(m_archive).fileName());
            return false;
        }
        const int compression = quint8(header.at(6));
        if (compression > 3) {
            m_result->error = tr("The compression is unknown.");
            return false;
        }
        m_result->info.compression = compression;
        const quint8 streamCode = quint8(header.at(8));
        const std::optional<Algorithm> objectAlgorithm = algorithmFromCode(quint8(header.at(9)));
        if (!objectAlgorithm) {
            m_result->error = tr("The object check algorithm is unknown.");
            return false;
        }
        m_result->info.objectAlgorithm = *objectAlgorithm;
        if (const std::optional<Algorithm> streamAlgorithm = algorithmFromCode(streamCode)) {
            m_result->info.streamAlgorithm = *streamAlgorithm;
            return true;
        }
        const QString encryption = encryptionName(streamCode);
        if (encryption.isEmpty()) {
            m_result->error = tr("The stream check algorithm is unknown.");
            return false;
        }
        m_result->info.encrypted = true;
        m_result->info.encryption = encryption;
        m_encryptionCode = streamCode;
        return true;
    }

    // The crypto subheaders, the keys, and a cascade's padding.
    bool openCipher(const QByteArray &headers, quint8 multiplier)
    {
        if (m_options.password.isEmpty()) {
            m_result->passwordNeeded = true;
            m_result->error = tr("The archive is encrypted (%1): it needs a password.")
                                  .arg(m_result->info.encryption);
            return false;
        }
        // The password, the archive's first 22 bytes, then the keyfile.
        QByteArray material = m_options.password;
        QByteArray subheaders;
        m_cipher = StreamCipher::create(m_encryptionCode, multiplier);
        if (!m_volumes->read(&subheaders, m_cipher->subheaderSize()))
            return false;
        material += headers.left(20) + subheaders.left(2);
        if (!m_options.keyfile.isEmpty()) {
            QFile keyfile(m_options.keyfile);
            if (!keyfile.open(QIODevice::ReadOnly)) {
                m_result->error = tr("The keyfile %1 could not be read.").arg(m_options.keyfile);
                return false;
            }
            material += keyfile.read(kKeyfileSize);
        }
        if (!progress())
            return false;
        StreamCipher::Opened opened = StreamCipher::Opened::WrongPassword;
        try {
            // Key derivation can take a minute: Stop is asked as it goes.
            opened = m_cipher->open(material, subheaders, [this] { return progress(); });
        } catch (const std::exception &e) {
            material.fill(0);
            m_result->error = tr("The keys could not be made: %1").arg(QString::fromLocal8Bit(e.what()));
            return false;
        }
        material.fill(0);
        if (opened == StreamCipher::Opened::Stopped)
            return false; // progress() said so.
        if (opened == StreamCipher::Opened::WrongPassword) {
            m_cipher.reset();
            m_result->wrongPassword = true;
            m_result->error = tr("Wrong password or keyfile.");
            return false;
        }
        if (m_cipher->padded()) {
            QByteArray size;
            if (!readStream(&size, 1))
                return false;
            QByteArray padding;
            if (!readStream(&padding, quint8(size.at(0))))
                return false;
        }
        return true;
    }

    // Stream bytes after the headers, decrypted when encrypted.
    bool readStream(QByteArray *data, qint64 size)
    {
        if (!m_volumes->read(data, size))
            return false;
        if (m_cipher)
            m_cipher->decrypt(data);
        return true;
    }

    bool readObject(quint16 nameSize, Checksum *object)
    {
        PeaEntry entry;
        QByteArray name;
        if (!readStream(&name, nameSize))
            return false;
        m_sums.both(name);
        entry.storedName = decodeName(name);
        QByteArray fields;
        if (!readStream(&fields, 8))
            return false;
        m_sums.both(fields);
        entry.modified = decodeTime(littleEndian<quint32>(fields), m_timeEncoding);
        entry.attributes = littleEndian<quint32>(fields, 4);
        entry.folder = (entry.attributes & kFolderAttribute) != 0;
        entry.path = m_paths.map(entry.storedName, entry.folder);
        if (entry.path.isEmpty()) {
            m_result->error = tr("The archive holds an unsafe name, so nothing is extracted: %1")
                                  .arg(entry.storedName);
            return false;
        }
        if (!entry.folder) {
            QByteArray size;
            if (!readStream(&size, 8))
                return false;
            m_sums.both(size);
            entry.size = qint64(littleEndian<quint64>(size));
            if (entry.size < 0) {
                m_result->error = tr("%1 has a wrong size: the archive is damaged.").arg(entry.storedName);
                return false;
            }
        }
        QFile out;
        if (m_extract) {
            const QString folder = m_options.outputFolder;
            if (entry.folder) {
                if (!QDir(folder).mkpath(entry.path)) {
                    m_result->error = tr("%1 could not be created.").arg(QDir(folder).filePath(entry.path));
                    return false;
                }
            } else {
                QDir(folder).mkpath(QFileInfo(entry.path).path());
                entry.path = freePath(folder, entry.path);
                out.setFileName(QDir(folder).filePath(entry.path));
                if (!out.open(QIODevice::WriteOnly)) {
                    m_result->error = tr("%1 could not be created.").arg(out.fileName());
                    return false;
                }
            }
        }
        if (!entry.folder && entry.size > 0) {
            const bool read = m_result->info.compression != 0 ? readCompressed(entry, out)
                                                              : readStored(entry, out);
            if (!read)
                return false;
        }
        if (out.isOpen()) {
            out.close();
            setTime(out.fileName(), entry.modified);
        }
        // check_obj
        if (m_result->info.objectAlgorithm != Algorithm::None) {
            QByteArray tag;
            if (!readStream(&tag, tagSize(m_result->info.objectAlgorithm)))
                return false;
            if (m_sums.stream)
                m_sums.stream->update(tag);
            if (object)
                entry.tagOk = object->final() == tag;
        }
        m_result->entries << entry;
        return true;
    }

    static void setTime(const QString &path, const QDateTime &time)
    {
        if (!time.isValid())
            return;
        QFile file(path);
        if (file.open(QIODevice::ReadWrite))
            file.setFileTime(time, QFileDevice::FileModificationTime);
    }

    bool write(QFile &out, const char *data, qint64 size)
    {
        if (!out.isOpen() || out.write(data, size) == size)
            return true;
        m_result->error = tr("%1 could not be written.").arg(out.fileName());
        return false;
    }

    bool readStored(const PeaEntry &entry, QFile &out)
    {
        QByteArray chunk;
        for (qint64 left = entry.size; left > 0;) {
            const qint64 piece = std::min(left, kChunk);
            if (!readStream(&chunk, piece))
                return false;
            m_sums.both(chunk);
            if (!write(out, chunk.constData(), piece))
                return false;
            left -= piece;
            if (left > 0 && (entry.size - left) % kBufferSize < kChunk && !progress())
                return false;
        }
        return true;
    }

    bool readCompressed(const PeaEntry &entry, QFile &out)
    {
        QByteArray field;
        if (!readStream(&field, 4))
            return false;
        m_sums.both(field);
        quint32 compressed = littleEndian<quint32>(field);
        QByteArray block;
        QByteArray plain;
        qint64 blockSize = 0;
        for (qint64 left = entry.size; left > 0; left -= blockSize) {
            if (compressed > kBufferSize) {
                m_result->error = tr("%1 has a wrong block size: the archive is damaged.").arg(entry.storedName);
                return false;
            }
            // The block, then the next block's size (or this one's, at the end).
            if (!readStream(&block, qint64(compressed) + 4))
                return false;
            if (m_sums.stream)
                m_sums.stream->update(block);
            blockSize = std::min(left, kBufferSize);
            const bool needed = m_check || m_extract;
            if (needed) {
                if (compressed < blockSize) {
                    plain.resize(blockSize);
                    uLongf size = uLongf(blockSize);
                    if (uncompress(reinterpret_cast<Bytef *>(plain.data()), &size,
                                   reinterpret_cast<const Bytef *>(block.constData()), uLong(compressed)) != Z_OK
                        || qint64(size) != blockSize) {
                        m_result->error = tr("%1 could not be decompressed: the archive is damaged.")
                                              .arg(entry.storedName);
                        return false;
                    }
                } else if (compressed == blockSize) {
                    plain = block.left(blockSize); // Stored as is.
                } else {
                    m_result->error = tr("%1 has a wrong block size: the archive is damaged.").arg(entry.storedName);
                    return false;
                }
                if (m_sums.object)
                    m_sums.object->update(plain);
                if (!write(out, plain.constData(), plain.size()))
                    return false;
            }
            const QByteArray next = block.right(4);
            if (m_sums.object)
                m_sums.object->update(next);
            compressed = littleEndian<quint32>(next);
            if (left > blockSize && !progress())
                return false;
        }
        if (compressed != blockSize) {
            m_result->error = tr("%1 does not have the size the archive gives: the archive is damaged.")
                                  .arg(entry.storedName);
            return false;
        }
        return true;
    }

    void finishStream(Checksum *stream)
    {
        // The EOA trigger, then the stream tag (authenticate_stream).
        QByteArray trigger;
        if (!readStream(&trigger, 4))
            return;
        if (trigger != QByteArray("EOA\0", 4)) {
            m_result->error = tr("The end of the archive is not marked: the archive is damaged.");
            return;
        }
        if (stream)
            stream->update(trigger);
        // Stored plain.
        QByteArray tag;
        const int size = m_cipher ? m_cipher->tagSize() : tagSize(m_result->info.streamAlgorithm);
        if (!m_volumes->read(&tag, size))
            return;
        if (m_cipher) {
            // Listing too: the names shown are what the password sealed,
            // not bits anyone could flip (EAX counts on its tag).
            const QByteArray expected = m_cipher->tag();
            m_result->streamOk = expected == tag;
            if (!m_check && expected != tag)
                m_result->error = tr("The archive is damaged or was changed: its contents do not match its tag.");
        } else if (stream) {
            m_result->streamOk = stream->final() == tag;
        }
        if (m_volumes->finish())
            progress();
    }

    QString m_archive;
    const PeaOptions &m_options;
    PeaResult *m_result;
    bool m_check;
    bool m_extract;
    quint8 m_timeEncoding = 0;
    std::unique_ptr<Volumes> m_volumes;
    quint8 m_encryptionCode = 0;
    std::unique_ptr<StreamCipher> m_cipher;
    Sums m_sums;
    PathMapper m_paths;
};

} // namespace

bool PeaResult::ok() const
{
    if (!error.isEmpty() || stopped || streamOk == false)
        return false;
    for (const std::optional<bool> &volume : volumesOk) {
        if (volume == false)
            return false;
    }
    for (const PeaEntry &entry : entries) {
        if (entry.tagOk == false)
            return false;
    }
    return true;
}

QStringList peaVolumes(const QString &archive)
{
    QString base;
    QString suffix;
    if (!splitVolumeName(archive, &base, &suffix))
        return {archive};
    QStringList volumes;
    for (int number = 1; QFileInfo::exists(volumeName(base, suffix, number)); ++number)
        volumes << volumeName(base, suffix, number);
    return volumes;
}

PeaResult readPea(const QString &archive, const PeaOptions &options)
{
    PeaResult result;
    Reader(archive, options, &result).run();
    return result;
}

} // namespace ceazip::pea
