// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the web search dialog
//
// Translated to C++/Qt 6 from PeaZip's unitweb.pas and peach.pas (run_websearch)
// (https://github.com/peazip/PeaZip, revision a0fcc32).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-11. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.

#include "app/WebSearchDialog.h"

#include "core/WebSearch.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QVBoxLayout>

namespace ceazip::app {

WebSearchDialog::WebSearchDialog(const QString &query, const QList<int> &engines, bool several, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Search the web"));
    m_query = new QLineEdit(query, this);
    m_query->setObjectName(QStringLiteral("query"));
    m_query->setPlaceholderText(tr("Text to search for"));
    m_several = new QCheckBox(tr("Search with several engines"), this);
    m_several->setObjectName(QStringLiteral("several"));
    m_several->setChecked(several);
    connect(m_several, &QCheckBox::clicked, this, &WebSearchDialog::severalClicked);

    auto *box = new QGroupBox(tr("Engines"), this);
    auto *grid = new QGridLayout(box);
    const QList<core::WebEngine> &all = core::webEngines();
    for (int i = 0; i < all.size(); ++i) {
        auto *engine = new QCheckBox(all.at(i).name, box);
        engine->setObjectName(QStringLiteral("engine%1").arg(i));
        connect(engine, &QCheckBox::clicked, this, [this, i]() { engineClicked(i); });
        grid->addWidget(engine, i / 3, i % 3);
        m_engines << engine;
    }
    bool any = false;
    for (int index : engines) {
        if (index >= 0 && index < m_engines.size() && (several || !any)) {
            m_engines.at(index)->setChecked(true);
            any = true;
        }
    }
    if (!any)
        m_engines.at(core::kDefaultWebEngine)->setChecked(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &WebSearchDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &WebSearchDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_query);
    layout->addWidget(m_several);
    layout->addWidget(box);
    layout->addWidget(buttons);
}

void WebSearchDialog::engineClicked(int index)
{
    if (m_several->isChecked()) {
        // Always one engine at least.
        if (engines().isEmpty())
            m_engines.at(index)->setChecked(true);
        return;
    }
    for (int i = 0; i < m_engines.size(); ++i)
        m_engines.at(i)->setChecked(i == index);
}

void WebSearchDialog::severalClicked()
{
    if (m_several->isChecked())
        return;
    const QList<int> checked = engines();
    engineClicked(checked.isEmpty() ? core::kDefaultWebEngine : checked.first());
}

QList<int> WebSearchDialog::engines() const
{
    QList<int> checked;
    for (int i = 0; i < m_engines.size(); ++i) {
        if (m_engines.at(i)->isChecked())
            checked << i;
    }
    return checked;
}

bool WebSearchDialog::several() const
{
    return m_several->isChecked();
}

QList<QUrl> WebSearchDialog::urls() const
{
    QList<QUrl> urls;
    const QList<int> checked = engines();
    for (int index : checked)
        urls << core::webSearchUrl(core::webEngines().at(index), m_query->text());
    return urls;
}

} // namespace ceazip::app
