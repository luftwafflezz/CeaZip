// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: table model of the items in an archive
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// Shows the grid that PeaZip fills in list_slt() (peach.pas). This first
// version is a flat list of every item; browsing folder by folder comes
// with the file and archive browser.

#pragma once

#include "core/backends/ArchiveListing.h"

#include <QAbstractTableModel>
#include <QIcon>

namespace ceazip::app {

class ArchiveModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        NameColumn,
        TypeColumn,
        SizeColumn,
        PackedSizeColumn,
        ModifiedColumn,
        AttributesColumn,
        ChecksumColumn,
        MethodColumn,
        ColumnCount
    };

    // Value to sort by: folders before files, numbers as numbers.
    static constexpr int SortRole = Qt::UserRole + 1;
    // The item's full path inside the archive.
    static constexpr int PathRole = Qt::UserRole + 2;

    explicit ArchiveModel(QObject *parent = nullptr);

    void setListing(const core::ArchiveListing &listing);
    void clear();
    const core::ArchiveListing &listing() const { return m_listing; }
    const core::ArchiveEntry &entry(int row) const { return m_listing.entries.at(row); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

private:
    QVariant displayData(const core::ArchiveEntry &entry, int column) const;
    QVariant sortData(const core::ArchiveEntry &entry, int column) const;

    core::ArchiveListing m_listing;
    QIcon m_folderIcon;
    QIcon m_fileIcon;
};

} // namespace ceazip::app
