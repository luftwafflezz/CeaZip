// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the freedesktop files and the application icon
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/AppIcon.h"
#include "core/AppInfo.h"

#include <QApplication>
#include <QFile>
#include <QIcon>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTest>

using namespace ceazip;

namespace {

const QString kData = QStringLiteral(CEAZIP_SOURCE_DIR "/data/");

QString dataFile(const QString &suffix)
{
    return kData + core::applicationId() + suffix;
}

// Runs a validator when installed; its output on failure.
void validate(const QString &program, const QStringList &arguments)
{
    const QString found = QStandardPaths::findExecutable(program);
    if (found.isEmpty())
        QSKIP(qPrintable(program + QStringLiteral(" is not installed")));
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(found, arguments);
    QVERIFY(process.waitForFinished(60000));
    QVERIFY2(process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0,
             process.readAll().constData());
}

} // namespace

class TestDesktopFiles : public QObject
{
    Q_OBJECT

private slots:
    void desktopEntry()
    {
        QFile file(dataFile(QStringLiteral(".desktop")));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
        const QString text = QString::fromUtf8(file.readAll());
        QVERIFY(text.contains(QStringLiteral("\nIcon=") + core::applicationId() + QLatin1Char('\n')));
        // The program CMake installs, with one place to open (main.cpp).
        QVERIFY(text.contains(QStringLiteral("\nExec=ceazip %f\n")));
        for (const char *type : {"application/zip", "application/x-7z-compressed", "application/x-compressed-tar",
                                 "application/vnd.rar", "application/x-pea"})
            QVERIFY2(text.contains(QLatin1String(type) + QLatin1Char(';')), type);
        validate(QStringLiteral("desktop-file-validate"), {file.fileName()});
    }

    void metainfo()
    {
        const QString path = dataFile(QStringLiteral(".metainfo.xml"));
        QFile file(path);
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(path));
        const QString text = QString::fromUtf8(file.readAll());
        QVERIFY(text.contains(QStringLiteral("<id>") + core::applicationId() + QStringLiteral("</id>")));
        QVERIFY(text.contains(QStringLiteral("<project_license>LGPL-3.0-or-later</project_license>")));
        QVERIFY(text.contains(QStringLiteral("PeaZip")));
        validate(QStringLiteral("appstreamcli"), {QStringLiteral("validate"), QStringLiteral("--no-net"),
                                                   QStringLiteral("--pedantic"), path});
    }

    // The .pea type, which shared-mime-info does not know.
    void peaMimeType()
    {
        QFile file(kData + QStringLiteral("ceazip-mime.xml"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(file.readAll());
        QVERIFY(text.contains(QStringLiteral("<mime-type type=\"application/x-pea\">")));
        QVERIFY(text.contains(QStringLiteral("<glob pattern=\"*.pea\"/>")));
    }

    // The icon: in every size the theme folders get, and the window's.
    void icon()
    {
        for (int size : {16, 32, 48, 64, 128, 256}) {
            const QString png = kData + QStringLiteral("icons/hicolor/%1x%1/apps/").arg(size)
                                + core::applicationId() + QStringLiteral(".png");
            QImage image(png);
            QVERIFY2(!image.isNull(), qPrintable(png));
            QCOMPARE(image.size(), QSize(size, size));
        }
        QVERIFY(QFile::exists(kData + QStringLiteral("icons/hicolor/scalable/apps/") + core::applicationId()
                              + QStringLiteral(".svg")));
        const QIcon icon = app::applicationIcon();
        QVERIFY(!icon.isNull());
        QCOMPARE(icon.pixmap(QSize(48, 48)).size(), QSize(48, 48));
    }
};

QTEST_MAIN(TestDesktopFiles)
#include "tst_desktopfiles.moc"
