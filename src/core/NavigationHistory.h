// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: the browser's back and forward history
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include "core/Location.h"

#include <QList>

#include <optional>

namespace ceazip::core {

// Back and forward stacks of places, for one window session. Moving back
// or forward is in two steps, so the window can first reach the place
// (listing an archive may fail or be cancelled) and only then record it.
class NavigationHistory
{
public:
    explicit NavigationHistory(const Location &start);

    const Location &current() const;

    // Going somewhere new: the current place goes on the back stack and the
    // forward stack is cleared. Nothing happens when location is current.
    void visit(const Location &location);

    std::optional<Location> backTarget() const;
    std::optional<Location> forwardTarget() const;
    // Call once the window has reached backTarget() / forwardTarget().
    void goBack();
    void goForward();
    // Forget the place Back (or Forward) would go to, when it is gone; the
    // one before it becomes the target.
    void dropBackTarget();
    // The current place becomes location, without a step in Back.
    void replaceCurrent(const Location &location);
    void dropForwardTarget();

    // Places kept on the back stack; older ones are dropped.
    static constexpr int kMaxBack = 100;

private:
    Location m_current;
    QList<Location> m_back;
    QList<Location> m_forward;
};

} // namespace ceazip::core
