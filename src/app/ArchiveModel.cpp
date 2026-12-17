// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: table model of the items in an archive
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "ArchiveModel.h"
#include "TextSafety.h"

#include "core/StringUtils.h"

#include <QFileIconProvider>

namespace ceazip::app {

namespace {

QString shortDate(const QString &sevenZipDate)
{
    // "2026-12-09 17:08:35.3145320" -> "2026-12-09 17:08:35"
    return sevenZipDate.left(19);
}

} // namespace

ArchiveModel::ArchiveModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    QFileIconProvider icons;
    m_folderIcon = icons.icon(QFileIconProvider::Folder);
    m_fileIcon = icons.icon(QFileIconProvider::File);
}

void ArchiveModel::setListing(const core::ArchiveListing &listing)
{
    setListing(listing, core::ArchiveTree(listing));
}

void ArchiveModel::setListing(const core::ArchiveListing &listing, core::ArchiveTree tree)
{
    m_listing = listing;
    m_tree = std::move(tree);
    showFolder(QString());
}

void ArchiveModel::showFolder(const QString &folder)
{
    beginResetModel();
    m_flat = false;
    m_folder = folder;
    m_rows = m_tree.children(folder);
    endResetModel();
}

void ArchiveModel::setFolder(const QString &folder)
{
    if (m_flat)
        m_folder = folder;
    else
        showFolder(folder);
}

void ArchiveModel::showFlat()
{
    beginResetModel();
    m_flat = true;
    m_rows = m_tree.listedItems();
    endResetModel();
}

void ArchiveModel::clear()
{
    setListing(core::ArchiveListing());
}

int ArchiveModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int ArchiveModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant ArchiveModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return QVariant();
    const core::ArchiveEntry &e = entry(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return displayData(e, index.column());
    case Qt::DecorationRole:
        if (index.column() == NameColumn)
            return e.isFolder ? m_folderIcon : m_fileIcon;
        return QVariant();
    case Qt::TextAlignmentRole:
        if (index.column() == SizeColumn || index.column() == PackedSizeColumn)
            return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        return QVariant();
    case Qt::ToolTipRole:
        if (index.column() == NameColumn)
            return plainTip(e.encrypted ? tr("%1 (encrypted)").arg(e.path) : e.path);
        return QVariant();
    case SortRole:
        return sortData(e, index.column());
    case PathRole:
        return e.path;
    case IsFolderRole:
        return e.isFolder;
    case SpellingsRole:
        return m_tree.spellings(m_rows.at(index.row()));
    case SpelledFullyRole:
        return m_tree.spelledFully(m_rows.at(index.row()));
    default:
        return QVariant();
    }
}

QVariant ArchiveModel::displayData(const core::ArchiveEntry &e, int column) const
{
    switch (column) {
    case NameColumn: {
        // PeaZip marks encrypted items with " *" after the name.
        const QString &name = m_flat ? e.path : e.name;
        return e.encrypted ? name + QStringLiteral(" *") : name;
    }
    case TypeColumn:
        return e.isFolder ? tr("Folder") : e.extension;
    case SizeColumn:
        return e.size ? core::niceNumber(*e.size) : QString();
    case PackedSizeColumn:
        return e.packedSize ? core::niceNumber(*e.packedSize) : QString();
    case ModifiedColumn:
        return shortDate(e.modified);
    case AttributesColumn:
        return e.attributes;
    case ChecksumColumn:
        return e.checksum;
    case MethodColumn:
        return e.method;
    default:
        return QVariant();
    }
}

QVariant ArchiveModel::sortData(const core::ArchiveEntry &e, int column) const
{
    // Folders before files is FoldersFirstProxy's job.
    switch (column) {
    case NameColumn:
        return (m_flat ? e.path : e.name).toLower();
    case TypeColumn:
        return e.extension.toLower();
    case SizeColumn:
        return QVariant::fromValue<qulonglong>(e.size.value_or(0));
    case PackedSizeColumn:
        return QVariant::fromValue<qulonglong>(e.packedSize.value_or(0));
    default:
        return displayData(e, column);
    }
}

QVariant ArchiveModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case NameColumn:
        return tr("Name");
    case TypeColumn:
        return tr("Type");
    case SizeColumn:
        return tr("Size");
    case PackedSizeColumn:
        return tr("Packed");
    case ModifiedColumn:
        return tr("Modified");
    case AttributesColumn:
        return tr("Attributes");
    case ChecksumColumn:
        return tr("CRC");
    case MethodColumn:
        return tr("Method");
    default:
        return QVariant();
    }
}

} // namespace ceazip::app
