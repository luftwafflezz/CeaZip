// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: names and comments from archives shown as text, never as HTML
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#pragma once

#include <QString>

class QProgressDialog;
class QWidget;

namespace ceazip::app {

// Qt shows a text that looks like HTML as HTML: in labels, message boxes
// and tooltips, and it loads the local files such a text names as images
// (<img src="/dev/zero"> never ends). Names and comments come from
// archives anyone can make, so message boxes and labels show their texts
// as plain text (unless allowRichText marks one), set before they are
// first laid out; tooltips go through plainTip. Once, at start; more
// calls do nothing.
void protectRichText();

// A box whose text is CeaZip's own HTML (About).
void allowRichText(QWidget *widget);

// While one lives, message boxes shown keep rich text (About Qt, which Qt
// builds itself).
class RichTextAllowed
{
public:
    RichTextAllowed();
    ~RichTextAllowed();
    RichTextAllowed(const RichTextAllowed &) = delete;
    RichTextAllowed &operator=(const RichTextAllowed &) = delete;
};

// Its label plain text: a progress dialog sizes its label as soon as the
// text is set, before anything could change it.
void plainLabelFor(QProgressDialog *progress);

// A tooltip that shows text as it is (rich text, escaped: Qt would take
// plain text that looks like HTML as HTML).
QString plainTip(const QString &text);

} // namespace ceazip::app
