// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the freedesktop files and the application icon
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/AppIcon.h"
#include "core/AppInfo.h"

#include <QApplication>
#include <QFile>
#include <QDir>
#include <QIcon>
#include <QMimeDatabase>
#include <QTemporaryDir>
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
    void initTestCase()
    {
        // CeaZip's MIME file installed as in a data folder, before the
        // system's.
        QVERIFY(m_xdg.isValid());
        QVERIFY(QDir().mkpath(m_xdg.filePath(QStringLiteral("mime/packages"))));
        QVERIFY(QFile::copy(kData + QStringLiteral("ceazip-mime.xml"),
                            m_xdg.filePath(QStringLiteral("mime/packages/ceazip.xml"))));
        qputenv("XDG_DATA_DIRS", QFile::encodeName(m_xdg.path()) + ":/usr/local/share:/usr/share");
    }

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
        // Not a file manager: folders keep opening in the desktop's own.
        QVERIFY(!text.contains(QStringLiteral("inode/directory")));
        validate(QStringLiteral("desktop-file-validate"), {file.fileName()});
    }

    // Every type listed is one shared-mime-info (or CeaZip's file) knows:
    // an unknown name associates nothing.
    void knownMimeTypes()
    {
        QFile file(dataFile(QStringLiteral(".desktop")));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(file.readAll());
        const qsizetype start = text.indexOf(QStringLiteral("\nMimeType=")) + 10;
        const QStringList types =
            text.mid(start, text.indexOf(QLatin1Char('\n'), start) - start).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        QVERIFY(types.size() > 30);
        QFile known(QStringLiteral("/usr/share/mime/types"));
        if (!known.open(QIODevice::ReadOnly))
            QSKIP("shared-mime-info is not installed");
        QStringList all = QString::fromUtf8(known.readAll()).split(QLatin1Char('\n'));
        QFile aliases(QStringLiteral("/usr/share/mime/aliases"));
        if (aliases.open(QIODevice::ReadOnly)) {
            const QStringList lines = QString::fromUtf8(aliases.readAll()).split(QLatin1Char('\n'));
            for (const QString &line : lines)
                all << line.section(QLatin1Char(' '), 0, 0);
        }
        all << QStringLiteral("application/x-pea");
        // Known only to newer shared-mime-info than some systems have
        // (Ubuntu 24.04's 2.4); any other unknown name is a mistake.
        const QStringList newer = {QStringLiteral("application/x-brotli"), QStringLiteral("application/vnd.efi.iso"),
                                   QStringLiteral("application/x-zpaq"), QStringLiteral("application/vnd.squashfs")};
        for (const QString &type : types)
            QVERIFY2(all.contains(type) || newer.contains(type), qPrintable(type));
        // The formats CeaZip opens that were missing.
        for (const char *type : {"application/x-ms-wim", "application/x-zpaq", "application/vnd.squashfs",
                                 "application/x-brotli"})
            QVERIFY2(types.contains(QLatin1String(type)), type);
        // Review finding: 7-Zip reads neither lz4 nor lzip, and CeaZip has
        // nothing else for them.
        for (const QString &type : types)
            QVERIFY2(!type.contains(QStringLiteral("lz4")) && !type.contains(QStringLiteral("lzip")), qPrintable(type));
    }

    // The file managers' menus: filled in by CMake, for the archives the
    // desktop entry lists.
    void menus()
    {
        QFile entry(dataFile(QStringLiteral(".desktop")));
        QVERIFY(entry.open(QIODevice::ReadOnly));
        QString types = QString::fromUtf8(entry.readAll());
        types = types.mid(types.indexOf(QStringLiteral("\nMimeType=")) + 10).section(QLatin1Char('\n'), 0, 0);
        const QDir menus(QStringLiteral(CEAZIP_MENUS_DIR));
        const QStringList files = {
            QStringLiteral("kde/ceazip-open.desktop"),      QStringLiteral("kde/ceazip-add.desktop"),
            QStringLiteral("kde/ceazip-extract.desktop"),   QStringLiteral("nemo/ceazip-open.nemo_action"),
            QStringLiteral("nemo/ceazip-open-here.nemo_action"), QStringLiteral("nemo/ceazip-add.nemo_action"),
            QStringLiteral("nemo/ceazip-extract.nemo_action"),
            QStringLiteral("nemo/ceazip-trash-extracted.nemo_action"),
            QStringLiteral("libfm/ceazip-open.desktop"),    QStringLiteral("libfm/ceazip-add.desktop"),
            QStringLiteral("libfm/ceazip-extract.desktop"), QStringLiteral("libfm/ceazip-trash-extracted.desktop"),
            QStringLiteral("nautilus/ceazip-nautilus.py"),  QStringLiteral("caja/ceazip-caja.py")};
        for (const QString &name : files) {
            QFile file(menus.filePath(name));
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
            const QString text = QString::fromUtf8(file.readAll());
            QVERIFY2(!text.contains(QStringLiteral("@CEAZIP")), qPrintable(name));
            QVERIFY2(text.contains(QStringLiteral("ceazip")), qPrintable(name));
            if (name.contains(QStringLiteral("extract")) || name.endsWith(QStringLiteral(".py")))
                QVERIFY2(text.contains(types), qPrintable(name));
        }
    }

    // The metainfo's release is CMake's version.
    void metainfoVersion()
    {
        QFile file(dataFile(QStringLiteral(".metainfo.xml")));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(file.readAll())
                    .contains(QStringLiteral("<release version=\"%1\"").arg(core::versionString())));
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

    // The .pea type, which shared-mime-info does not know: by name, and by
    // content only when it is a PEA header.
    void peaMimeType()
    {
        // initTestCase put the data folder first: Qt reads its XML.
        const QMimeDatabase db;
        QCOMPARE(db.mimeTypeForFile(QStringLiteral("a.pea"), QMimeDatabase::MatchExtension).name(),
                 QStringLiteral("application/x-pea"));
        QByteArray header("\xea\x01\x05\x02\x00\x01\x30\x01\x01\x00\x00\x00POD\x00", 16);
        QCOMPARE(db.mimeTypeForData(header).name(), QStringLiteral("application/x-pea"));
        // Two bytes that happen to fit are not enough.
        header.replace(12, 3, "xyz");
        QVERIFY(db.mimeTypeForData(header).name() != QStringLiteral("application/x-pea"));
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

private:
    QTemporaryDir m_xdg;
};

QTEST_MAIN(TestDesktopFiles)
#include "tst_desktopfiles.moc"
