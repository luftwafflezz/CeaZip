// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/AppInfo
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/AppInfo.h"

#include "core/BuildInfo.h"

#include <QTest>

class TestAppInfo : public QObject
{
    Q_OBJECT

private slots:
    void versionMatchesBuild()
    {
        const QVersionNumber v = ceazip::core::version();
        QCOMPARE(v.majorVersion(), CEAZIP_VERSION_MAJOR);
        QCOMPARE(v.minorVersion(), CEAZIP_VERSION_MINOR);
        QCOMPARE(v.microVersion(), CEAZIP_VERSION_PATCH);
        QCOMPARE(QVersionNumber::fromString(ceazip::core::versionString()), v);
    }

    void namesAreSet()
    {
        QCOMPARE(ceazip::core::applicationName(), QStringLiteral("CeaZip"));
        QVERIFY(!ceazip::core::organizationName().isEmpty());
        QVERIFY(ceazip::core::homepageUrl().startsWith(QStringLiteral("https://")));
    }

    // The freedesktop id: the .desktop file's, the icon's and the
    // metainfo's name.
    void applicationId()
    {
        QCOMPARE(ceazip::core::applicationId(), QStringLiteral("io.github.luftwafflezz.CeaZip"));
    }

    void creditsPeaZip()
    {
        const QString credit = ceazip::core::peazipCredit();
        QVERIFY(credit.contains(QStringLiteral("PeaZip")));
        QVERIFY(credit.contains(QStringLiteral("Giorgio Tani")));
    }
};

QTEST_GUILESS_MAIN(TestAppInfo)
#include "tst_appinfo.moc"
