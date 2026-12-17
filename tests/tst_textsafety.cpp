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
#include <QToolTip>
#include <QProgressDialog>

#include <functional>

#include <atomic>
#include <thread>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace ceazip;

// Whether anything opened fifo for reading while show ran.
bool opensFifo(const QByteArray &fifo, const std::function<void()> &show)
{
    std::atomic<bool> opened{false};
    std::atomic<bool> done{false};
    // Opening the writing end without blocking works only while something
    // reads.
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
    show();
    QTest::qWait(100);
    done = true;
    watch.join();
    return opened;
}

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

    // Review finding: labels showed names on disk as HTML too (entities
    // stand for '/': "&#47;dev&#47;zero"). Labels are plain text.
    void labelsLoadNothing()
    {
        QTemporaryDir dir;
        const QByteArray fifo = QFile::encodeName(dir.filePath(QStringLiteral("fifo")));
        QCOMPARE(mkfifo(fifo.constData(), 0600), 0);
        const QString image =
            QStringLiteral("<img src=\"%1\">").arg(QFile::decodeName(fifo).replace(QLatin1Char('/'), QStringLiteral("&#47;")));
        QLabel label(image);
        QVERIFY(!opensFifo(fifo, [&label] {
            label.show();
            QVERIFY(QTest::qWaitForWindowExposed(&label));
        }));
        QCOMPARE(label.textFormat(), Qt::PlainText);
        // A progress dialog's label, sized as its text is set once shown.
        QProgressDialog progress;
        app::plainLabelFor(&progress);
        progress.show();
        QVERIFY(QTest::qWaitForWindowExposed(&progress));
        QVERIFY(!opensFifo(fifo, [&progress, &image] { progress.setLabelText(image); }));
        // Shown without it, too.
        QProgressDialog other;
        other.show();
        QVERIFY(QTest::qWaitForWindowExposed(&other));
        QVERIFY(!opensFifo(fifo, [&other, &image] { other.setLabelText(image); }));
    }

    // Tooltips stay rich text: plainTip escapes them.
    void tooltipsStayRich()
    {
        QLabel anchor(QStringLiteral("x"));
        anchor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&anchor));
        QToolTip::showText(anchor.mapToGlobal(QPoint(1, 1)), app::plainTip(QStringLiteral("<b>x</b>")), &anchor);
        QLabel *tip = nullptr;
        QTRY_VERIFY((tip = [] {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (w->inherits("QTipLabel") && w->isVisible())
                    return qobject_cast<QLabel *>(w);
            }
            return static_cast<QLabel *>(nullptr);
        }()));
        QVERIFY(tip->textFormat() != Qt::PlainText);
        QToolTip::hideText();
    }

    // About Qt is Qt's own HTML.
    void richTextWhereAllowed()
    {
        app::RichTextAllowed allow;
        QMessageBox box(QMessageBox::Information, QStringLiteral("t"), QStringLiteral("<b>about</b>"));
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QVERIFY(box.textFormat() != Qt::PlainText);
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
