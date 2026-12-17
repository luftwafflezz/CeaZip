// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/Location
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Location.h"

#include <QHash>
#include <QTest>

using namespace ceazip::core;

Q_DECLARE_METATYPE(ceazip::core::Location)

namespace {

const QString kHome = QStringLiteral("/home/u");

PathKind fakeProbe(const QString &path)
{
    static const QHash<QString, PathKind> kinds{
        {QStringLiteral("/home"), PathKind::Folder},
        {QStringLiteral("/home/u"), PathKind::Folder},
        {QStringLiteral("/home/u/docs"), PathKind::Folder},
        {QStringLiteral("/home/u/a.zip"), PathKind::File},
        {QStringLiteral("/home/u/notes.txt"), PathKind::File},
        {QStringLiteral("/home/u/My Files"), PathKind::Folder},
        {QStringLiteral("/home/u/My Files/fotos été.zip"), PathKind::File},
    };
    return kinds.value(path, PathKind::Missing);
}

bool zipOnly(const QString &path)
{
    return path.endsWith(QStringLiteral(".zip"));
}

} // namespace

class TestLocation : public QObject
{
    Q_OBJECT

private slots:
    void parent_data()
    {
        QTest::addColumn<Location>("location");
        QTest::addColumn<Location>("expected");

        QTest::newRow("disk") << diskLocation("/home/u") << diskLocation("/home");
        QTest::newRow("root") << diskLocation("/") << diskLocation("/");
        QTest::newRow("archive folder")
            << archiveLocation("/d/a.zip", "x/y") << archiveLocation("/d/a.zip", "x");
        QTest::newRow("archive top folder")
            << archiveLocation("/d/a.zip", "x") << archiveLocation("/d/a.zip");
        QTest::newRow("archive root") << archiveLocation("/d/a.zip") << diskLocation("/d");
    }

    void parent()
    {
        QFETCH(Location, location);
        QFETCH(Location, expected);
        QCOMPARE(ceazip::core::parent(location), expected);
    }

    void constructorsClean()
    {
        QCOMPARE(diskLocation("/home/u/../u/").folder, QStringLiteral("/home/u"));
        QCOMPARE(archiveLocation("/d/a.zip", "/x/y/").folder, QStringLiteral("x/y"));
        QVERIFY(!diskLocation("/home").isInArchive());
        QVERIFY(archiveLocation("/d/a.zip").isInArchive());
    }

    void addressText_data()
    {
        QTest::addColumn<Location>("location");
        QTest::addColumn<QString>("text");

        QTest::newRow("disk") << diskLocation("/home/u") << "/home/u";
        QTest::newRow("archive root") << archiveLocation("/d/a.zip") << "/d/a.zip";
        QTest::newRow("archive folder") << archiveLocation("/d/a.zip", "x/y") << "/d/a.zip/x/y";
    }

    void addressText()
    {
        QFETCH(Location, location);
        QFETCH(QString, text);
        QCOMPARE(ceazip::core::addressText(location), text);
    }

    void parseAddress_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("found");
        QTest::addColumn<Location>("location");
        QTest::addColumn<QString>("selected");

        QTest::newRow("home") << "~" << true << diskLocation("/home/u") << "";
        QTest::newRow("trailing slash") << "~/docs/" << true << diskLocation("/home/u/docs") << "";
        QTest::newRow("absolute") << "/home/u/docs" << true << diskLocation("/home/u/docs") << "";
        QTest::newRow("root") << "/" << true << diskLocation("/") << "";
        QTest::newRow("dot dot") << "~/docs/.." << true << diskLocation("/home/u") << "";
        QTest::newRow("archive") << "/home/u/a.zip" << true << archiveLocation("/home/u/a.zip") << "";
        QTest::newRow("archive folder")
            << "~/a.zip/x/y/" << true << archiveLocation("/home/u/a.zip", "x/y") << "";
        QTest::newRow("plain file")
            << "~/notes.txt" << true << diskLocation("/home/u") << "notes.txt";
        QTest::newRow("spacesAndAccents") << "~/My Files/fotos été.zip/a b" << true
                                          << archiveLocation("/home/u/My Files/fotos été.zip", "a b")
                                          << "";
        QTest::newRow("path below plain file") << "~/notes.txt/x" << false << Location() << "";
        QTest::newRow("missing") << "~/missing" << false << Location() << "";
        QTest::newRow("relative") << "docs" << false << Location() << "";
        QTest::newRow("empty") << "" << false << Location() << "";
        QTest::newRow("other user's home") << "~bob/x" << false << Location() << "";
        // Review finding: a name ending in a space, given on the command
        // line, lost it. The address bar trims what is typed itself.
        QTest::newRow("trailing space kept") << "/home/u/a.zip " << false << Location() << "";
    }

    void parseAddress()
    {
        QFETCH(QString, text);
        QFETCH(bool, found);
        QFETCH(Location, location);
        QFETCH(QString, selected);
        const std::optional<Target> target =
            ceazip::core::parseAddress(text, kHome, fakeProbe, zipOnly);
        QCOMPARE(target.has_value(), found);
        if (!target)
            return;
        QCOMPARE(target->location, location);
        QCOMPARE(target->selected, selected);
    }

    void probeDiskSeesRealFiles()
    {
        QCOMPARE(probeDisk(QStringLiteral(CEAZIP_TEST_DATA_DIR)), PathKind::Folder);
        QCOMPARE(probeDisk(QStringLiteral(CEAZIP_TEST_DATA_DIR "/7z/list-7z.txt")), PathKind::File);
        QCOMPARE(probeDisk(QStringLiteral(CEAZIP_TEST_DATA_DIR "/nothing-here")), PathKind::Missing);
    }
};

QTEST_GUILESS_MAIN(TestLocation)
#include "tst_location.moc"
