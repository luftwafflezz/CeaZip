// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: sorting that keeps folders before files
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QSortFilterProxyModel>

namespace ceazip::app {

// Sorts by sortRole() like QSortFilterProxyModel, but folders (items whose
// ArchiveModel::IsFolderRole is true) come before files in both orders, as
// in PeaZip.
class FoldersFirstProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit FoldersFirstProxy(QObject *parent = nullptr);

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
};

} // namespace ceazip::app
