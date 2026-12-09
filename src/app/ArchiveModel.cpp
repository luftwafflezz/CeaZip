// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: table model of the items in an archive
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "ArchiveModel.h"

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
    beginResetModel();
    m_listing = listing;
    endResetModel();
}

void ArchiveModel::clear()
{
    setListing(core::ArchiveListing());
}

int ArchiveModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_listing.entries.size());
}

int ArchiveModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant ArchiveModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_listing.entries.size())
        return QVariant();
    const core::ArchiveEntry &e = m_listing.entries.at(index.row());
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
            return e.encrypted ? tr("%1 (encrypted)").arg(e.path) : e.path;
        return QVariant();
    case SortRole:
        return sortData(e, index.column());
    case PathRole:
        return e.path;
    default:
        return QVariant();
    }
}

QVariant ArchiveModel::displayData(const core::ArchiveEntry &e, int column) const
{
    switch (column) {
    case NameColumn:
        // PeaZip marks encrypted items with " *" after the name.
        return e.encrypted ? e.path + QStringLiteral(" *") : e.path;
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
    // PeaZip sorts with a prefix that puts folders first (prefixd/prefixf).
    const QString folderFirst = e.isFolder ? QStringLiteral("0") : QStringLiteral("1");
    switch (column) {
    case NameColumn:
        return folderFirst + e.path.toLower();
    case TypeColumn:
        return folderFirst + e.extension.toLower();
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
