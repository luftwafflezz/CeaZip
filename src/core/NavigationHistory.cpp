// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the browser's back and forward history
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "NavigationHistory.h"

namespace ceazip::core {

NavigationHistory::NavigationHistory(const Location &start)
    : m_current(start)
{
}

const Location &NavigationHistory::current() const
{
    return m_current;
}

void NavigationHistory::visit(const Location &location)
{
    if (location == m_current)
        return;
    m_back.append(m_current);
    if (m_back.size() > kMaxBack)
        m_back.removeFirst();
    m_forward.clear();
    m_current = location;
}

std::optional<Location> NavigationHistory::backTarget() const
{
    if (m_back.isEmpty())
        return std::nullopt;
    return m_back.last();
}

std::optional<Location> NavigationHistory::forwardTarget() const
{
    if (m_forward.isEmpty())
        return std::nullopt;
    return m_forward.last();
}

void NavigationHistory::goBack()
{
    if (m_back.isEmpty())
        return;
    m_forward.append(m_current);
    m_current = m_back.takeLast();
}

void NavigationHistory::goForward()
{
    if (m_forward.isEmpty())
        return;
    m_back.append(m_current);
    m_current = m_forward.takeLast();
}

void NavigationHistory::dropBackTarget()
{
    if (!m_back.isEmpty())
        m_back.removeLast();
}

void NavigationHistory::replaceCurrent(const Location &location)
{
    m_current = location;
}

void NavigationHistory::dropForwardTarget()
{
    if (!m_forward.isEmpty())
        m_forward.removeLast();
}

} // namespace ceazip::core
