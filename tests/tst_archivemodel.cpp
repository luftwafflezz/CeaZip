// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/ArchiveModel
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/ArchiveModel.h"
#include "app/FoldersFirstProxy.h"

#include "core/backends/SevenZipListParser.h"

#include <QFile>

#include <QSignalSpy>
#include <QSortFilterProxyModel>
#include <QTest>
#include <QTextDocument>

using namespace ceazip;
using app::ArchiveModel;

namespace {

core::ArchiveEntry file(const QString &path, quint64 size)
{
    core::ArchiveEntry e;
    e.path = path;
    e.name = path.section(QLatin1Char('/'), -1);
    e.extension = QStringLiteral(".txt");
    e.size = size;
    e.packedSize = size / 2;
    e.modified = QStringLiteral("2026-12-09 17:08:35.3145320");
    e.checksum = QStringLiteral("ED6F7A7A");
    e.method = QStringLiteral("LZMA2:12");
    return e;
}

core::ArchiveEntry folder(const QString &path)
{
    core::ArchiveEntry e;
    e.path = path;
    e.name = path;
    e.isFolder = true;
    return e;
}

core::ArchiveListing fixtureListing()
{
    QFile file(QStringLiteral(CEAZIP_TEST_DATA_DIR "/7z/list-7z.txt"));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("cannot read list-7z.txt");
    return core::parseSevenZipTechnicalListing(QString::fromUtf8(file.readAll()));
}

QStringList column(const QAbstractItemModel &model, int role, int column = 0)
{
    QStringList values;
    for (int row = 0; row < model.rowCount(); ++row)
        values << model.data(model.index(row, column), role).toString();
    return values;
}

core::ArchiveListing sampleListing()
{
    core::ArchiveListing listing;
    listing.valid = true;
    listing.entries = {file(QStringLiteral("Docs/b.txt"), 2048), folder(QStringLiteral("z-dir")),
                       file(QStringLiteral("c.txt"), 900)};
    return listing;
}

} // namespace

class TestArchiveModel : public QObject
{
    Q_OBJECT

private slots:
    void emptyByDefault()
    {
        ArchiveModel model;
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.columnCount(), int(ArchiveModel::ColumnCount));
    }

    void setListingResetsModel()
    {
        ArchiveModel model;
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        model.setListing(sampleListing());
        QCOMPARE(reset.size(), 1);
        QCOMPARE(model.rowCount(), 3);
        model.clear();
        QCOMPARE(model.rowCount(), 0);
        QVERIFY(!model.listing().valid);
    }

    void flatTableHasNoChildren()
    {
        ArchiveModel model;
        model.setListing(sampleListing());
        QCOMPARE(model.rowCount(model.index(0, 0)), 0);
        QCOMPARE(model.columnCount(model.index(0, 0)), 0);
    }

    void displayedValues()
    {
        ArchiveModel model;
        model.setListing(sampleListing());
        model.showFlat();
        auto text = [&](int row, int column) {
            return model.data(model.index(row, column)).toString();
        };
        QCOMPARE(text(0, ArchiveModel::NameColumn), QStringLiteral("Docs/b.txt"));
        QCOMPARE(text(0, ArchiveModel::TypeColumn), QStringLiteral(".txt"));
        QCOMPARE(text(0, ArchiveModel::SizeColumn), QStringLiteral("2.0 KB"));
        QCOMPARE(text(0, ArchiveModel::PackedSizeColumn), QStringLiteral("1.0 KB"));
        QCOMPARE(text(0, ArchiveModel::ModifiedColumn), QStringLiteral("2026-12-09 17:08:35"));
        QCOMPARE(text(0, ArchiveModel::ChecksumColumn), QStringLiteral("ED6F7A7A"));
        QCOMPARE(text(0, ArchiveModel::MethodColumn), QStringLiteral("LZMA2:12"));
        QCOMPARE(text(1, ArchiveModel::TypeColumn), QStringLiteral("Folder"));
        // Unknown sizes stay blank rather than showing 0.
        QCOMPARE(text(1, ArchiveModel::SizeColumn), QString());
    }

    // Review finding: a name shown as HTML in its tooltip could load any
    // local file (<img src="/dev/zero"> never ends). Shown as it is.
    void tooltipShowsNameAsText()
    {
        core::ArchiveListing listing;
        listing.valid = true;
        listing.entries << file(QStringLiteral("<img src=\"/dev/zero\">"), 1);
        ArchiveModel model;
        model.setListing(listing);
        model.showFlat();
        const QString tip = model.data(model.index(0, ArchiveModel::NameColumn), Qt::ToolTipRole).toString();
        QTextDocument document;
        document.setHtml(tip);
        QVERIFY2(Qt::mightBeRichText(tip), qPrintable(tip));
        QCOMPARE(document.toPlainText(), QStringLiteral("<img src=\"/dev/zero\">"));
    }

    void encryptedItemsAreMarked()
    {
        core::ArchiveListing listing = sampleListing();
        listing.entries[0].encrypted = true;
        ArchiveModel model;
        model.setListing(listing);
        model.showFlat();
        QCOMPARE(model.data(model.index(0, ArchiveModel::NameColumn)).toString(),
                 QStringLiteral("Docs/b.txt *"));
        QVERIFY(model.data(model.index(0, ArchiveModel::NameColumn), Qt::ToolTipRole)
                    .toString()
                    .contains(QStringLiteral("encrypted")));
        // The path role is the real path, without the marker.
        QCOMPARE(model.data(model.index(0, 0), ArchiveModel::PathRole).toString(),
                 QStringLiteral("Docs/b.txt"));
    }

    void sortsFoldersFirstAndSizesAsNumbers()
    {
        ArchiveModel model;
        model.setListing(sampleListing());
        model.showFlat();
        app::FoldersFirstProxy proxy;
        proxy.setSourceModel(&model);
        proxy.setSortRole(ArchiveModel::SortRole);

        proxy.sort(ArchiveModel::NameColumn, Qt::AscendingOrder);
        auto pathAt = [&](int row) {
            return proxy.data(proxy.index(row, 0), ArchiveModel::PathRole).toString();
        };
        QCOMPARE(pathAt(0), QStringLiteral("z-dir"));
        QCOMPARE(pathAt(1), QStringLiteral("c.txt")); // case-insensitive
        QCOMPARE(pathAt(2), QStringLiteral("Docs/b.txt"));

        // By number: 900 before 2048, although "900 B" sorts after "2.0 KB".
        proxy.sort(ArchiveModel::SizeColumn, Qt::AscendingOrder);
        QCOMPARE(pathAt(1), QStringLiteral("c.txt"));
        QCOMPARE(pathAt(2), QStringLiteral("Docs/b.txt"));
    }

    void showsRootFolder()
    {
        ArchiveModel model;
        model.setListing(fixtureListing());
        QVERIFY(!model.isFlat());
        QCOMPARE(model.folder(), QString());
        QStringList names = column(model, Qt::DisplayRole);
        names.sort();
        QCOMPARE(names, (QStringList{"-dash%.txt", "dir"}));
    }

    void showsSubfolderByName()
    {
        ArchiveModel model;
        model.setListing(fixtureListing());
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        model.showFolder(QStringLiteral("dir"));
        QCOMPARE(reset.size(), 1);
        QCOMPARE(model.folder(), QStringLiteral("dir"));
        QCOMPARE(column(model, Qt::DisplayRole), QStringList{"a.txt"});
        // Paths stay full, for extraction.
        QCOMPARE(column(model, ArchiveModel::PathRole), QStringList{"dir/a.txt"});
    }

    void flatShowsEveryEntryWithPaths()
    {
        ArchiveModel model;
        model.setListing(fixtureListing());
        model.showFolder(QStringLiteral("dir"));
        model.showFlat();
        QVERIFY(model.isFlat());
        QCOMPARE(model.rowCount(), int(model.listing().entries.size()));
        QCOMPARE(model.rowCount(), 3);
        QVERIFY(column(model, Qt::DisplayRole).contains(QStringLiteral("dir/a.txt")));
        // Showing a folder again leaves flat view.
        model.showFolder(QString());
        QVERIFY(!model.isFlat());
        QCOMPARE(model.rowCount(), 2);
    }

    void setFolderInFlatViewKeepsRows()
    {
        ArchiveModel model;
        model.setListing(fixtureListing());
        model.showFlat();
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        model.setFolder(QStringLiteral("dir"));
        QCOMPARE(reset.size(), 0);
        QVERIFY(model.isFlat());
        QCOMPARE(model.folder(), QStringLiteral("dir"));
        QCOMPARE(model.rowCount(), 3);
        // In browse view it shows the folder.
        model.showFolder(QString());
        model.setFolder(QStringLiteral("dir"));
        QCOMPARE(column(model, Qt::DisplayRole), QStringList{"a.txt"});
    }

    void syntheticFoldersAreFolders()
    {
        // sampleListing records no "Docs" folder, only Docs/b.txt.
        ArchiveModel model;
        model.setListing(sampleListing());
        const int row = int(column(model, Qt::DisplayRole).indexOf(QStringLiteral("Docs")));
        QVERIFY(row >= 0);
        QVERIFY(model.data(model.index(row, 0), ArchiveModel::IsFolderRole).toBool());
        QCOMPARE(model.data(model.index(row, ArchiveModel::TypeColumn)).toString(),
                 QStringLiteral("Folder"));
        QCOMPARE(model.data(model.index(row, 0), ArchiveModel::PathRole).toString(),
                 QStringLiteral("Docs"));
        QVERIFY(model.tree().contains(QStringLiteral("Docs")));
        model.showFolder(QStringLiteral("Docs"));
        QCOMPARE(column(model, Qt::DisplayRole), QStringList{"b.txt"});
    }

    void foldersFirstBothOrders()
    {
        ArchiveModel model;
        model.setListing(sampleListing()); // root: Docs/, z-dir/, c.txt
        app::FoldersFirstProxy proxy;
        proxy.setSourceModel(&model);
        proxy.setSortRole(ArchiveModel::SortRole);

        proxy.sort(ArchiveModel::NameColumn, Qt::AscendingOrder);
        QCOMPARE(column(proxy, Qt::DisplayRole), (QStringList{"Docs", "z-dir", "c.txt"}));
        proxy.sort(ArchiveModel::NameColumn, Qt::DescendingOrder);
        QCOMPARE(column(proxy, Qt::DisplayRole), (QStringList{"z-dir", "Docs", "c.txt"}));
        proxy.sort(ArchiveModel::SizeColumn, Qt::DescendingOrder);
        QCOMPARE(column(proxy, Qt::DisplayRole).last(), QStringLiteral("c.txt"));
    }

    void headers()
    {
        ArchiveModel model;
        QCOMPARE(model.headerData(ArchiveModel::NameColumn, Qt::Horizontal).toString(),
                 QStringLiteral("Name"));
        QVERIFY(!model.headerData(0, Qt::Vertical).isValid());
    }
};

QTEST_MAIN(TestArchiveModel)
#include "tst_archivemodel.moc"
