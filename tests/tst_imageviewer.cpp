// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/ImageViewer
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/ImageViewer.h"

#include "WindowTestSupport.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QScrollArea>
#include <QWheelEvent>
#include <QApplication>
#include <QTest>

using namespace ceazip;

class TestImageViewer : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        // The trash under the test's own folder.
        qputenv("HOME", QFile::encodeName(m_tmp.path()));
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_tmp.filePath(QStringLiteral("share"))));
        // Qt's trash needs the data folder (~/.local/share) to exist.
        QVERIFY(QDir().mkpath(m_tmp.filePath(QStringLiteral("share"))));
    }

    void init()
    {
        m_watchers = std::make_unique<QObject>();
        m_images.clear();
        const QString folder = m_tmp.filePath(QStringLiteral("pictures-%1").arg(m_round++));
        QVERIFY(QDir().mkpath(folder));
        const QList<QSize> sizes = {QSize(400, 300), QSize(40, 30), QSize(3000, 100)};
        for (int i = 0; i < sizes.size(); ++i) {
            QImage image(sizes.at(i), QImage::Format_RGB32);
            image.fill(Qt::gray);
            const QString path = folder + QStringLiteral("/%1.png").arg(i);
            QVERIFY(image.save(path));
            m_images << path;
        }
    }

    // Opened on the chosen image, at 100% or fitted when larger
    // (applyzoom 'open'); Right, Left, Home and End move.
    void movesBetweenImages()
    {
        app::ImageViewer viewer(m_images, 1);
        viewer.resize(800, 600);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QCOMPARE(viewer.currentImage(), m_images.at(1));
        QCOMPARE(viewer.zoom(), 100.0);
        QVERIFY(viewer.windowTitle().contains(QStringLiteral("1.png")));
        QTest::keyClick(&viewer, Qt::Key_Right);
        QCOMPARE(viewer.currentImage(), m_images.at(2));
        QVERIFY(viewer.zoom() < 100.0); // 3000 wide: fitted.
        QTest::keyClick(&viewer, Qt::Key_Right); // No wrapping.
        QCOMPARE(viewer.currentImage(), m_images.at(2));
        QTest::keyClick(&viewer, Qt::Key_Home);
        QCOMPARE(viewer.currentImage(), m_images.at(0));
        QTest::keyClick(&viewer, Qt::Key_Left);
        QCOMPARE(viewer.currentImage(), m_images.at(0));
        QTest::keyClick(&viewer, Qt::Key_End);
        QCOMPARE(viewer.currentImage(), m_images.at(2));
    }

    void zooms()
    {
        app::ImageViewer viewer(m_images, 1);
        viewer.resize(800, 600);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QTest::keyClick(&viewer, Qt::Key_Plus);
        QCOMPARE(viewer.zoom(), 115.0);
        QTest::keyClick(&viewer, Qt::Key_Minus);
        QTest::keyClick(&viewer, Qt::Key_Minus);
        QCOMPARE(viewer.zoom(), 87.0);
        QTest::keyClick(&viewer, Qt::Key_2);
        QCOMPARE(viewer.zoom(), 200.0);
        // The shown picture follows: 40 x 30 at 200%.
        QCOMPARE(viewer.findChild<QWidget *>(QStringLiteral("picture"))->size(), QSize(80, 60));
        QTest::keyClick(&viewer, Qt::Key_0); // Fit.
        QVERIFY(viewer.zoom() > 200.0);
        QVERIFY(viewer.windowTitle().contains(QStringLiteral("%")));
    }

    // Delete: to the trash after asking; then the next image.
    void trash()
    {
        app::ImageViewer viewer(m_images, 1);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        testsupport::whenShown<QMessageBox>(m_watchers.get(), [](QMessageBox *box) {
            box->button(QMessageBox::No)->click();
        });
        QTest::keyClick(&viewer, Qt::Key_Delete);
        QVERIFY(QFile::exists(m_images.at(1)));
        testsupport::whenShown<QMessageBox>(m_watchers.get(), [](QMessageBox *box) {
            box->button(QMessageBox::Yes)->click();
        });
        QTest::keyClick(&viewer, Qt::Key_Delete);
        QVERIFY(!QFile::exists(m_images.at(1)));
        QVERIFY(!QDir(m_tmp.filePath(QStringLiteral("share/Trash/files"))).isEmpty());
        QCOMPARE(viewer.currentImage(), m_images.at(2));
    }

    // An image that cannot be read: said so, and the others still shown.
    void unreadable()
    {
        QFile bad(m_images.at(1));
        QVERIFY(bad.open(QIODevice::WriteOnly | QIODevice::Truncate) && bad.write("no") == 2);
        bad.close();
        app::ImageViewer viewer(m_images, 1);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QVERIFY(!viewer.findChild<QLabel *>(QStringLiteral("message"))->text().isEmpty());
        QVERIFY(viewer.findChild<QLabel *>(QStringLiteral("message"))->isVisible());
        QTest::keyClick(&viewer, Qt::Key_Right);
        QVERIFY(!viewer.findChild<QLabel *>(QStringLiteral("message"))->isVisible());
        QVERIFY(viewer.findChild<QWidget *>(QStringLiteral("picture"))->isVisible());
    }

    // Zoomed far in, only what shows is drawn: no copy of the image at
    // that size (a 3000 x 2000 photo at 1000% would be 2.4 GB).
    void bigZoomDrawsOnlyWhatShows()
    {
        QImage big(3000, 2000, QImage::Format_RGB32);
        big.fill(Qt::red);
        const QString path = m_tmp.filePath(QStringLiteral("big.png"));
        QVERIFY(big.save(path));
        big = QImage();
        app::ImageViewer viewer({path}, 0);
        viewer.resize(800, 600);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        const qint64 before = peakMemory();
        QTest::keyClick(&viewer, Qt::Key_5);
        for (int i = 0; i < 3; ++i)
            QTest::keyClick(&viewer, Qt::Key_Plus);
        QCOMPARE(viewer.zoom(), 1000.0);
        auto *scroll = viewer.findChild<QScrollArea *>();
        const QImage shown = scroll->viewport()->grab().toImage();
        QCOMPARE(QColor(shown.pixel(shown.width() / 2, shown.height() / 2)), QColor(Qt::red));
        QVERIFY2(peakMemory() - before < 300 * 1024, qPrintable(QString::number(peakMemory() - before)));
    }

    // Ctrl and the wheel zoom, also when the zoomed image scrolls; the
    // wheel alone then scrolls and never runs into the next image.
    void wheel()
    {
        app::ImageViewer viewer(m_images, 0);
        viewer.resize(800, 600);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QWidget *viewport = viewer.findChild<QScrollArea *>()->viewport();
        QTest::keyClick(&viewer, Qt::Key_5);
        spin(viewport, -120, Qt::ControlModifier);
        QCOMPARE(viewer.zoom(), 400.0);
        for (int i = 0; i < 30; ++i)
            spin(viewport, -120);
        QCOMPARE(viewer.currentImage(), m_images.at(0));
        // Fitted again: the wheel moves between images, a notch (120) at a
        // time, however a touchpad cuts it up.
        QTest::keyClick(&viewer, Qt::Key_0);
        for (int i = 0; i < 4; ++i)
            spin(viewport, -15);
        QCOMPARE(viewer.currentImage(), m_images.at(0));
        for (int i = 0; i < 4; ++i)
            spin(viewport, -15);
        QCOMPARE(viewer.currentImage(), m_images.at(1));
    }

    // Images over Qt's usual 256 MB reading limit still open (72 MP).
    void largeImageOpens()
    {
        const QString path = m_tmp.filePath(QStringLiteral("large.png"));
        {
            QImage large(9000, 8000, QImage::Format_RGB32);
            large.fill(Qt::blue);
            QVERIFY(large.save(path, "PNG", 0));
        }
        app::ImageViewer viewer({path}, 0);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QVERIFY2(!viewer.findChild<QLabel *>(QStringLiteral("message"))->isVisible(),
                 qPrintable(viewer.findChild<QLabel *>(QStringLiteral("message"))->text()));
    }

    // Shown as the camera meant: the orientation tag applied.
    void orientation()
    {
        app::ImageViewer viewer({QStringLiteral(CEAZIP_TEST_DATA_DIR "/images/turned.jpg")}, 0);
        viewer.resize(800, 600);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QTest::keyClick(&viewer, Qt::Key_1);
        QCOMPARE(viewer.findChild<QWidget *>(QStringLiteral("picture"))->size(), QSize(20, 40));
    }

    // Full screen keeps a zoom the user chose.
    void fullScreenKeepsZoom()
    {
        app::ImageViewer viewer(m_images, 1);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        QTest::keyClick(&viewer, Qt::Key_2);
        QTest::keyClick(&viewer, Qt::Key_Return);
        QCOMPARE(viewer.zoom(), 200.0);
    }

private:
    static void spin(QWidget *target, int delta, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        const QPointF at(target->width() / 2.0, target->height() / 2.0);
        QWheelEvent event(at, target->mapToGlobal(at), QPoint(), QPoint(0, delta), Qt::NoButton, modifiers,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(target, &event);
    }

    // The process's peak memory (VmHWM), in KiB.
    static qint64 peakMemory()
    {
        QFile status(QStringLiteral("/proc/self/status"));
        if (!status.open(QIODevice::ReadOnly))
            return 0;
        for (const QByteArray &line : status.readAll().split('\n')) {
            if (line.startsWith("VmHWM:"))
                return line.mid(6).trimmed().split(' ').first().toLongLong();
        }
        return 0;
    }

    QTemporaryDir m_tmp;
    std::unique_ptr<QObject> m_watchers;
    QStringList m_images;
    int m_round = 0;
};

QTEST_MAIN(TestImageViewer)
#include "tst_imageviewer.moc"
