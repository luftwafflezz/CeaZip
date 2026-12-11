// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/ImageResizeDialog and app/ImageCropDialog
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/ImageCropDialog.h"
#include "app/ImageResizeDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QTest>

using namespace ceazip::app;

class TestImageDialogs : public QObject
{
    Q_OBJECT

private slots:
    // unitimgres: the action, size, percent and format chosen.
    void resizeOptions()
    {
        ImageResizeDialog dialog(QSize(400, 300), ImageJob{});
        auto *action = dialog.findChild<QComboBox *>(QStringLiteral("action"));
        auto *width = dialog.findChild<QSpinBox *>(QStringLiteral("width"));
        auto *height = dialog.findChild<QSpinBox *>(QStringLiteral("height"));
        auto *format = dialog.findChild<QComboBox *>(QStringLiteral("format"));
        QCOMPARE(action->count(), 4);
        QCOMPARE(format->count(), 8);
        // Keep: no size to give.
        action->setCurrentIndex(0);
        QVERIFY(!width->isEnabled());
        action->setCurrentIndex(1);
        QVERIFY(width->isEnabled());
        // The aspect ratio of the (first) image: 400 x 300.
        QVERIFY(dialog.findChild<QCheckBox *>(QStringLiteral("aspect"))->isChecked());
        width->setValue(200);
        QCOMPARE(height->value(), 150);
        height->setValue(600);
        QCOMPARE(width->value(), 800);
        dialog.findChild<QCheckBox *>(QStringLiteral("aspect"))->setChecked(false);
        width->setValue(10);
        QCOMPARE(height->value(), 600);
        format->setCurrentIndex(3);
        const ImageJob job = dialog.job();
        QCOMPARE(job.resize.mode, ResizeMode::Resize);
        QCOMPARE(job.resize.size, QSize(10, 600));
        QCOMPARE(job.format, ImageFormat::Jpeg);
        // The JPEG quality only for JPEG.
        QVERIFY(dialog.findChild<QSpinBox *>(QStringLiteral("quality"))->isEnabled());
        format->setCurrentIndex(4);
        QVERIFY(!dialog.findChild<QSpinBox *>(QStringLiteral("quality"))->isEnabled());
    }

    // Percent: 100% both at first; fit modes keep the aspect ratio
    // themselves (setformaspect).
    void percentAndFit()
    {
        ImageResizeDialog dialog(QSize(400, 300), ImageJob{});
        dialog.findChild<QComboBox *>(QStringLiteral("action"))->setCurrentIndex(1);
        dialog.findChild<QCheckBox *>(QStringLiteral("percent"))->setChecked(true);
        QCOMPARE(dialog.findChild<QSpinBox *>(QStringLiteral("width"))->value(), 100);
        QCOMPARE(dialog.findChild<QSpinBox *>(QStringLiteral("height"))->value(), 100);
        dialog.findChild<QSpinBox *>(QStringLiteral("width"))->setValue(50);
        QCOMPARE(dialog.findChild<QSpinBox *>(QStringLiteral("height"))->value(), 50);
        QVERIFY(dialog.job().resize.percent);
        dialog.findChild<QComboBox *>(QStringLiteral("action"))->setCurrentIndex(2);
        QVERIFY(!dialog.findChild<QCheckBox *>(QStringLiteral("percent"))->isEnabled());
        QVERIFY(!dialog.findChild<QCheckBox *>(QStringLiteral("percent"))->isChecked());
        QCOMPARE(dialog.job().resize.mode, ResizeMode::FitTo);
    }

    // Resizing to pixels starts at the image's own size (PeaZip's
    // prepareFormImgRes), not the last one: OK alone changes nothing.
    void resizeStartsAtTheImageSize()
    {
        ImageJob last;
        last.resize.mode = ResizeMode::Resize;
        last.resize.size = QSize(1024, 768);
        ImageResizeDialog dialog(QSize(400, 300), last);
        QCOMPARE(dialog.job().resize.size, QSize(400, 300));
    }

    // Shown again as last chosen.
    void remembers()
    {
        ImageJob last;
        last.resize.mode = ResizeMode::FitToLargest;
        last.resize.size = QSize(1920, 1080);
        last.format = ImageFormat::Png;
        last.jpegQuality = 70;
        ImageResizeDialog dialog(QSize(400, 300), last);
        const ImageJob job = dialog.job();
        QCOMPARE(job.resize.mode, ResizeMode::FitToLargest);
        QCOMPARE(job.resize.size, QSize(1920, 1080));
        QCOMPARE(job.format, ImageFormat::Png);
        QCOMPARE(job.jpegQuality, 70);
    }

    // unitimgcrop: the four cuts, in pixels or percent.
    void crop()
    {
        ImageCropDialog dialog(Crop{1, 2, 3, 4}, false);
        QCOMPARE(dialog.findChild<QSpinBox *>(QStringLiteral("top"))->value(), 1);
        dialog.findChild<QSpinBox *>(QStringLiteral("right"))->setValue(9);
        dialog.findChild<QCheckBox *>(QStringLiteral("percent"))->setChecked(true);
        QCOMPARE(dialog.crop().right, 9);
        QCOMPARE(dialog.crop().left, 3);
        QVERIFY(dialog.percent());
        // Percentages up to 99 a side.
        QCOMPARE(dialog.findChild<QSpinBox *>(QStringLiteral("top"))->maximum(), 99);
    }
};

QTEST_MAIN(TestImageDialogs)
#include "tst_imagedialogs.moc"
