// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/TextSafety
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/TextSafety.h"

#include <QApplication>
#include <QFile>
#include <QThread>
#include <QTimer>
#include <QLabel>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>

#include <atomic>
#include <thread>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace ceazip;

class TestTextSafety : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { app::protectRichText(); }

    // Review finding: an archive's comment or names shown as rich text
    // loaded local files as images (<img src="/dev/zero"> never ends). A
    // message box naming one opens nothing.
    void messageBoxesLoadNothing()
    {
        QTemporaryDir dir;
        const QByteArray fifo = QFile::encodeName(dir.filePath(QStringLiteral("fifo")));
        QCOMPARE(mkfifo(fifo.constData(), 0600), 0);
        std::atomic<bool> opened{false};
        std::atomic<bool> done{false};
        // Opening the writing end without blocking works only while
        // something reads.
        std::thread watch([&]() {
            while (!done) {
                const int fd = ::open(fifo.constData(), O_WRONLY | O_NONBLOCK);
                if (fd >= 0) {
                    opened = true;
                    ::close(fd);
                }
                QThread::msleep(2);
            }
        });
        const QString image = QStringLiteral("<img src=\"%1\">").arg(QFile::decodeName(fifo));
        QMessageBox box(QMessageBox::Warning, QStringLiteral("t"), QStringLiteral("Wrong password for %1.").arg(image));
        box.setInformativeText(image);
        QTimer::singleShot(200, &box, &QDialog::accept);
        box.exec();
        done = true;
        watch.join();
        QVERIFY(!opened);
    }

    // A tooltip of any text shows that text, tags and all.
    void plainTipShowsTheText()
    {
        const QString text = QStringLiteral("<img src=\"/dev/zero\"> <b>bold</b> & co\nline two");
        QTextDocument document;
        document.setHtml(app::plainTip(text));
        QCOMPARE(document.toPlainText().replace(QChar::LineSeparator, QLatin1Char('\n')), text);
        QCOMPARE(app::plainTip(QString()), QString());
    }

    // Message boxes show their texts as they are, unless marked as rich.
    void messageBoxesArePlain()
    {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("t"), QStringLiteral("<a href=\"x\">name</a>"));
        box.setInformativeText(QStringLiteral("<b>more</b>"));
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QCOMPARE(box.textFormat(), Qt::PlainText);
        auto *informative = box.findChild<QLabel *>(QStringLiteral("qt_msgbox_informativelabel"));
        QVERIFY(informative);
        QCOMPARE(informative->textFormat(), Qt::PlainText);

        QMessageBox rich(QMessageBox::Information, QStringLiteral("t"), QStringLiteral("<b>about</b>"));
        app::allowRichText(&rich);
        rich.show();
        QVERIFY(QTest::qWaitForWindowExposed(&rich));
        QCOMPARE(rich.textFormat(), Qt::RichText);
    }
};

QTEST_MAIN(TestTextSafety)
#include "tst_textsafety.moc"
