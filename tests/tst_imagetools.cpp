// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/ImageTools
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/ImageTools.h"

#include <QBuffer>
#include <QFile>
#include <QtEndian>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::app;

namespace {

// width x height, red at the top left pixel, blue at the top right.
QImage marked(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::white);
    image.setPixel(0, 0, qRgb(255, 0, 0));
    image.setPixel(width - 1, 0, qRgb(0, 0, 255));
    return image;
}

// A PNG chunk: its length, type, data and CRC-32 (over type and data).
QByteArray pngChunk(const QByteArray &type, const QByteArray &data)
{
    const QByteArray body = type + data;
    quint32 sum = 0xffffffffu;
    for (const char c : body) {
        sum ^= quint8(c);
        for (int bit = 0; bit < 8; ++bit)
            sum = (sum >> 1) ^ (0xedb88320u & (0u - (sum & 1u)));
    }
    QByteArray length(4, '\0');
    qToBigEndian<quint32>(quint32(data.size()), length.data());
    QByteArray crc(4, '\0');
    qToBigEndian<quint32>(~sum, crc.data());
    return length + body + crc;
}

// An acTL chunk: the number of frames, played forever.
QByteArray acTL(quint32 frames)
{
    QByteArray data(8, '\0');
    qToBigEndian<quint32>(frames, data.data());
    return pngChunk("acTL", data);
}

// A small red PNG, as Qt writes it: signature, IHDR, then IDAT... IEND.
QByteArray redPng()
{
    QImage image(4, 2, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

constexpr qsizetype kAfterIhdr = 8 + 25;

} // namespace

class TestImageTools : public QObject
{
    Q_OBJECT

private slots:
    // checkimgsupported: the formats PeaZip edits.
    void editableImages()
    {
        for (const char *name : {"a.png", "a.JPG", "a.jpeg", "a.bmp", "a.tif", "a.tiff", "a.jfif", "a.jpe"})
            QVERIFY2(isEditableImage(QLatin1String(name)), name);
        for (const char *name : {"a.gif", "a.webp", "a.txt", "png"})
            QVERIFY2(!isEditableImage(QLatin1String(name)), name);
    }

    // browser_imgtransform's sizes: resize to the size or a percentage;
    // fit inside a box, or the largest side to the box's largest; never
    // enlarged when fitting.
    void sizes()
    {
        ResizeOptions o;
        o.mode = ResizeMode::Keep;
        QCOMPARE(resizedSize(QSize(400, 300), o), QSize(400, 300));
        o.mode = ResizeMode::Resize;
        o.size = QSize(100, 50);
        QCOMPARE(resizedSize(QSize(400, 300), o), QSize(100, 50));
        o.percent = true;
        o.size = QSize(50, 10);
        QCOMPARE(resizedSize(QSize(400, 300), o), QSize(200, 30));
        o.size = QSize(1, 1);
        QCOMPARE(resizedSize(QSize(40, 30), o), QSize(1, 1)); // At least a pixel.
        o.percent = false;
        o.mode = ResizeMode::FitTo;
        o.size = QSize(200, 200);
        QCOMPARE(resizedSize(QSize(400, 300), o), QSize(200, 150));
        QCOMPARE(resizedSize(QSize(300, 400), o), QSize(150, 200));
        QCOMPARE(resizedSize(QSize(100, 50), o), QSize(100, 50)); // Smaller: kept.
        o.mode = ResizeMode::FitToLargest;
        o.size = QSize(1024, 768);
        // A portrait photo on a landscape screen: its height to 1024.
        QCOMPARE(resizedSize(QSize(3000, 4000), o), QSize(768, 1024));
        QCOMPARE(resizedSize(QSize(4000, 3000), o), QSize(1024, 768));
        QCOMPARE(resizedSize(QSize(800, 600), o), QSize(800, 600));
        // Only the largest sides compare, as PeaZip: 1000 < 1024, kept.
        QCOMPARE(resizedSize(QSize(1000, 900), o), QSize(1000, 900));
        QCOMPARE(resizedSize(QSize(2048, 2000), o), QSize(1024, 1000));
    }

    // browser_imgcrop: pixels or percentages cut from each side; nothing
    // when the cuts meet.
    void crops()
    {
        QCOMPARE(cropRect(QSize(100, 50), {5, 10, 20, 30}, false), std::optional<QRect>(QRect(20, 5, 50, 35)));
        QCOMPARE(cropRect(QSize(200, 100), {10, 10, 25, 25}, true), std::optional<QRect>(QRect(50, 10, 100, 80)));
        QCOMPARE(cropRect(QSize(100, 50), {25, 25, 0, 0}, false), std::nullopt);
        QCOMPARE(cropRect(QSize(100, 50), {0, 0, 60, 40}, false), std::nullopt);
        QCOMPARE(cropRect(QSize(100, 50), {-1, 0, 0, 0}, false), std::nullopt);
    }

    void turns()
    {
        const QImage image = marked(4, 2);
        const QImage left = turned(image, Turn::Left);
        QCOMPARE(left.size(), QSize(2, 4));
        QCOMPARE(left.pixel(0, 3), qRgb(255, 0, 0)); // Top left goes to bottom left.
        const QImage right = turned(image, Turn::Right);
        QCOMPARE(right.pixel(1, 0), qRgb(255, 0, 0));
        const QImage half = turned(image, Turn::Half);
        QCOMPARE(half.pixel(3, 1), qRgb(255, 0, 0));
        const QImage flipped = turned(image, Turn::Flip); // Upside down.
        QCOMPARE(flipped.pixel(0, 1), qRgb(255, 0, 0));
        const QImage mirrored = turned(image, Turn::Mirror); // Left to right.
        QCOMPARE(mirrored.pixel(3, 0), qRgb(255, 0, 0));
        QCOMPARE(mirrored.pixel(0, 0), qRgb(0, 0, 255));
    }

    // A whole job on a file: replacing it, or beside it as "name - 1".
    void jobs()
    {
        QTemporaryDir dir;
        const QString png = dir.filePath(QStringLiteral("a.png"));
        QVERIFY(marked(40, 20).save(png));
        ImageJob job;
        job.turn = Turn::Left;
        QString error;
        QCOMPARE(runImageJob(png, job, &error), png);
        QCOMPARE(QImage(png).size(), QSize(20, 40));
        // Beside it, converted to JPEG: "a.jpg", or "a - 1.jpg" when taken.
        job = ImageJob{};
        job.replace = false;
        job.resize.mode = ResizeMode::Resize;
        job.resize.size = QSize(10, 20);
        job.format = ImageFormat::Jpeg;
        const QString jpg = runImageJob(png, job, &error);
        QCOMPARE(jpg, dir.filePath(QStringLiteral("a.jpg")));
        QCOMPARE(QImageReader(jpg).format(), QByteArray("jpeg"));
        QCOMPARE(QImage(jpg).size(), QSize(10, 20));
        QCOMPARE(runImageJob(png, job, &error), dir.filePath(QStringLiteral("a - 1.jpg")));
        // Not replacing, same format: "a - 1.png".
        job.format = ImageFormat::Keep;
        QCOMPARE(runImageJob(png, job, &error), dir.filePath(QStringLiteral("a - 1.png")));
        QCOMPARE(QImage(png).size(), QSize(20, 40)); // The original as it was.
        // Cropping past the image: nothing written, and why.
        job = ImageJob{};
        job.crop = Crop{30, 30, 0, 0};
        QCOMPARE(runImageJob(png, job, &error), QString());
        QVERIFY(!error.isEmpty());
        // Not an image: nothing written.
        const QString bad = dir.filePath(QStringLiteral("bad.png"));
        QFile file(bad);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("not an image") > 0);
        file.close();
        error.clear();
        QCOMPARE(runImageJob(bad, ImageJob{}, &error), QString());
        QVERIFY(!error.isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("not an image"));
    }

    // Review finding: Qt reads an animated PNG as its first frame only,
    // and says it has one: replacing it kept that frame alone.
    void animatedPngIsNotReplaced()
    {
        QTemporaryDir dir;
        const QString png = dir.filePath(QStringLiteral("moving.png"));
        QImage image(4, 2, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(png));
        // An acTL chunk after IHDR makes it animated (its frames are not
        // needed for the check).
        QFile file(png);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray bytes = file.readAll();
        file.close();
        QByteArray chunk("acTL");
        chunk += QByteArray::fromHex("0000000200000000");
        QByteArray crc(4, '\0');
        quint32 sum = 0xffffffffu; // PNG's CRC-32, over the type and data.
        for (const char c : std::as_const(chunk)) {
            sum ^= quint8(c);
            for (int bit = 0; bit < 8; ++bit)
                sum = (sum >> 1) ^ (0xedb88320u & (0u - (sum & 1u)));
        }
        qToBigEndian<quint32>(~sum, crc.data());
        QByteArray length(4, '\0');
        qToBigEndian<quint32>(8, length.data());
        bytes.insert(8 + 25, length + chunk + crc); // After the signature and IHDR.
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
        file.close();
        QVERIFY(!QImage(png).isNull());
        ImageJob job;
        job.turn = Turn::Right;
        QString error;
        QCOMPARE(runImageJob(png, job, &error), QString());
        QVERIFY2(error.contains(QStringLiteral("moving.png")), qPrintable(error));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), bytes);
    }

    // Review finding: the count shown was wrong (a huge acTL count came
    // out as 1073741824; an image outside the animation was not counted),
    // and malformed files must not hang the check or change its decision.
    void malformedPngs_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<bool>("replaced");
        QTest::addColumn<QString>("message");
        const QByteArray png = redPng();
        const QByteArray fcTL = pngChunk("fcTL", QByteArray(26, '\0'));
        QTest::newRow("image not in the animation")
            << QByteArray(png).insert(kAfterIhdr, acTL(2)) << false << QStringLiteral("has 3 pages");
        QTest::newRow("image is the first frame")
            << QByteArray(png).insert(kAfterIhdr, acTL(2) + fcTL) << false << QStringLiteral("has 2 pages");
        QTest::newRow("absurd count")
            << QByteArray(png).insert(kAfterIhdr, acTL(0xffffffffu)) << false << QStringLiteral("has several pages");
        QTest::newRow("no frames")
            << QByteArray(png).insert(kAfterIhdr, acTL(0)) << false << QStringLiteral("has several pages");
        // Not animated: an acTL after the image data does not count.
        QTest::newRow("acTL after IDAT")
            << QByteArray(png).insert(png.size() - 12, acTL(2)) << true << QString();
        QTest::newRow("truncated") << png.left(kAfterIhdr + 4) << false << QStringLiteral("could not be read");
        QByteArray huge(8, '\0');
        qToBigEndian<quint32>(0xfffffff0u, huge.data());
        huge.replace(4, 4, "tEXt");
        QTest::newRow("huge chunk") << QByteArray(png).insert(kAfterIhdr, huge) << false
                                    << QStringLiteral("could not be read");
        QTest::newRow("huge chunk after acTL")
            << QByteArray(png).insert(kAfterIhdr, acTL(2) + huge) << false << QStringLiteral("has 2 pages");
    }

    void malformedPngs()
    {
        QFETCH(QByteArray, bytes);
        QFETCH(bool, replaced);
        QFETCH(QString, message);
        QTemporaryDir dir;
        const QString png = dir.filePath(QStringLiteral("odd.png"));
        QFile file(png);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        ImageJob job;
        job.turn = Turn::Right;
        QString error;
        const QString written = runImageJob(png, job, &error);
        QCOMPARE(written.isEmpty(), !replaced);
        if (!replaced) {
            QVERIFY2(error.contains(message), qPrintable(error));
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), bytes);
        }
    }

    // An image of several pages (TIFF): replacing would keep the first
    // only, so it is refused; beside it, the first page is written.
    void severalPagesAreNotReplaced()
    {
        // Review finding: without qt6-imageformats (no TIFF), makepkg's
        // check failed here.
        if (!QImageReader::supportedImageFormats().contains("tiff"))
            QSKIP("Qt reads no TIFF here (qt6-imageformats)");
        QTemporaryDir dir;
        const QString tif = dir.filePath(QStringLiteral("pages.tif"));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/images/three-pages.tif"), tif));
        QVERIFY(QFile::setPermissions(tif, QFile::ReadOwner | QFile::WriteOwner));
        const QByteArray before = [&tif]() {
            QFile f(tif);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        }();
        ImageJob job;
        job.turn = Turn::Right;
        QString error;
        QCOMPARE(runImageJob(tif, job, &error), QString());
        QVERIFY2(error.contains(QStringLiteral("pages.tif")) && error.contains(QStringLiteral("3")), qPrintable(error));
        QFile f(tif);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), before);
        job.replace = false;
        QCOMPARE(runImageJob(tif, job, &error), dir.filePath(QStringLiteral("pages - 1.tif")));
    }

    // Errors name the file.
    void errorsNameTheFile()
    {
        QTemporaryDir dir;
        const QString png = dir.filePath(QStringLiteral("named.png"));
        QVERIFY(QImage(4, 4, QImage::Format_RGB32).save(png));
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner));
        ImageJob job;
        job.replace = false;
        QString error;
        QCOMPARE(runImageJob(png, job, &error), QString());
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY2(error.contains(QStringLiteral("named.png")), qPrintable(error));
    }

    // Transparent pixels become white in JPEG (black otherwise).
    void transparencyOnWhite()
    {
        QTemporaryDir dir;
        const QString png = dir.filePath(QStringLiteral("clear.png"));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/images/clear.png"), png));
        ImageJob job;
        job.format = ImageFormat::Jpeg;
        QString error;
        const QString jpg = runImageJob(png, job, &error);
        QVERIFY2(!jpg.isEmpty(), qPrintable(error));
        QVERIFY(qGray(QImage(jpg).pixel(6, 6)) > 240);
    }

    // The size an image is shown at: with its orientation tag applied.
    void shownSize()
    {
        QCOMPARE(imageSize(QStringLiteral(CEAZIP_TEST_DATA_DIR "/images/turned.jpg")), QSize(20, 40));
        QCOMPARE(imageSize(QStringLiteral(CEAZIP_TEST_DATA_DIR "/images/clear.png")), QSize(8, 8));
    }

    // Converting writes a new file even when replacing (as PeaZip), but
    // never over another: b.png to TIFF is b.tif, or b - 1.tif when b.tif
    // exists; b.png stays.
    void convertingKeepsOtherFiles()
    {
        if (!QImageReader::supportedImageFormats().contains("tiff"))
            QSKIP("Qt reads no TIFF here (qt6-imageformats)");
        QTemporaryDir dir;
        const QString png = dir.filePath(QStringLiteral("b.png"));
        QVERIFY(marked(8, 8).save(png));
        ImageJob job;
        job.format = ImageFormat::Tiff;
        QString error;
        const QString tif = runImageJob(png, job, &error);
        QCOMPARE(tif, dir.filePath(QStringLiteral("b.tif")));
        QCOMPARE(QImageReader(tif).format(), QByteArray("tiff"));
        QVERIFY(QFile::exists(png));
        QCOMPARE(runImageJob(png, job, &error), dir.filePath(QStringLiteral("b - 1.tif")));
        QCOMPARE(QImage(tif).size(), QSize(8, 8));
    }
};

QTEST_GUILESS_MAIN(TestImageTools)
#include "tst_imagetools.moc"
