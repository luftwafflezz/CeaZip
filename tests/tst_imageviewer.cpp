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
        QCOMPARE(viewer.findChild<QLabel *>(QStringLiteral("picture"))->pixmap().size(), QSize(80, 60));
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
        QVERIFY(!viewer.findChild<QLabel *>(QStringLiteral("picture"))->text().isEmpty());
        QTest::keyClick(&viewer, Qt::Key_Right);
        QVERIFY(!viewer.findChild<QLabel *>(QStringLiteral("picture"))->pixmap().isNull());
    }

private:
    QTemporaryDir m_tmp;
    std::unique_ptr<QObject> m_watchers;
    QStringList m_images;
    int m_round = 0;
};

QTEST_MAIN(TestImageViewer)
#include "tst_imageviewer.moc"
