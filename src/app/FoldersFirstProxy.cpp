// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: sorting that keeps folders before files
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "FoldersFirstProxy.h"

#include "ArchiveModel.h"

namespace ceazip::app {

FoldersFirstProxy::FoldersFirstProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
}

bool FoldersFirstProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    const bool leftFolder = left.data(ArchiveModel::IsFolderRole).toBool();
    const bool rightFolder = right.data(ArchiveModel::IsFolderRole).toBool();
    if (leftFolder != rightFolder) {
        // Descending order reverses lessThan(), so the answer is reversed
        // too to keep folders first.
        return sortOrder() == Qt::AscendingOrder ? leftFolder : rightFolder;
    }
    return QSortFilterProxyModel::lessThan(left, right);
}

} // namespace ceazip::app
