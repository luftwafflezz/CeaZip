// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: table model of the items in an archive
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// Shows the grid that PeaZip fills in list_slt() (peach.pas). This first
// version is a flat list of every item; browsing folder by folder comes
// with the file and archive browser.

#pragma once

#include "core/ArchiveTree.h"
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
    // The item's full path inside the archive, as listed (folders the
    // archive does not record: their path, see core::ArchiveTree).
    static constexpr int PathRole = Qt::UserRole + 2;
    // True for folders.
    static constexpr int IsFolderRole = Qt::UserRole + 3;
    // The names 7-Zip finds the item by: its path, and other spellings of
    // a folder the archive does not record (core::ArchiveTree::spellings).
    static constexpr int SpellingsRole = Qt::UserRole + 4;
    // False for a folder spelled more ways than SpellingsRole gives
    // (core::ArchiveTree::spelledFully).
    static constexpr int SpelledFullyRole = Qt::UserRole + 5;

    explicit ArchiveModel(QObject *parent = nullptr);

    // Shows the listing's root folder.
    void setListing(const core::ArchiveListing &listing);
    // The same, with listing's tree built already.
    void setListing(const core::ArchiveListing &listing, core::ArchiveTree tree);
    void clear();
    const core::ArchiveListing &listing() const { return m_listing; }
    const core::ArchiveTree &tree() const { return m_tree; }
    const core::ArchiveEntry &entry(int row) const { return m_tree.items().at(m_rows.at(row)); }

    // Shows the items directly inside folder ("" for the root; a path
    // without leading or trailing '/'): PeaZip's browse view. Names are
    // shown without their folder.
    void showFolder(const QString &folder);
    // Shows every listed item with its full path: PeaZip's flat view.
    void showFlat();
    // Moves to folder: in browse view, as showFolder(); in flat view, the
    // rows stay as they are (every item) and only folder() changes.
    void setFolder(const QString &folder);
    bool isFlat() const { return m_flat; }
    // The folder shown by showFolder(); kept while flat.
    QString folder() const { return m_folder; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

private:
    QVariant displayData(const core::ArchiveEntry &entry, int column) const;
    QVariant sortData(const core::ArchiveEntry &entry, int column) const;

    core::ArchiveListing m_listing;
    core::ArchiveTree m_tree;
    QList<int> m_rows; // Indexes into m_tree.items() of the rows shown.
    QString m_folder;
    bool m_flat = false;
    QIcon m_folderIcon;
    QIcon m_fileIcon;
};

} // namespace ceazip::app
