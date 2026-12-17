// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: names and comments from archives shown as text, never as HTML
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/TextSafety.h"

#include <QApplication>
#include <QEvent>
#include <QLabel>
#include <QMessageBox>
#include <QProgressDialog>
#include <QVariant>

namespace ceazip::app {

namespace {

constexpr const char *kRichText = "ceazipRichText";
int g_richTextAllowed = 0;

bool richAllowed(QWidget *widget)
{
    if (g_richTextAllowed > 0)
        return true;
    for (QWidget *w = widget; w; w = w->parentWidget()) {
        if (w->property(kRichText).toBool())
            return true;
    }
    return false;
}

class PlainMessageBoxes : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        // Polish comes before the box is first laid out, which loads what
        // the HTML names.
        if (event->type() == QEvent::Polish || event->type() == QEvent::Show) {
            if (auto *box = qobject_cast<QMessageBox *>(watched)) {
                if (!richAllowed(box)) {
                    box->setTextFormat(Qt::PlainText);
                    if (auto *informative = box->findChild<QLabel *>(QStringLiteral("qt_msgbox_informativelabel")))
                        informative->setTextFormat(Qt::PlainText);
                }
            } else if (auto *label = qobject_cast<QLabel *>(watched)) {
                // Every label (tooltips, escaped by plainTip, aside).
                if (!label->inherits("QTipLabel") && label->textFormat() == Qt::AutoText && !richAllowed(label))
                    label->setTextFormat(Qt::PlainText);
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

} // namespace

void protectRichText()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    if (qApp)
        qApp->installEventFilter(new PlainMessageBoxes(qApp));
}

RichTextAllowed::RichTextAllowed()
{
    ++g_richTextAllowed;
}

RichTextAllowed::~RichTextAllowed()
{
    --g_richTextAllowed;
}

void plainLabelFor(QProgressDialog *progress)
{
    auto *label = new QLabel(progress);
    label->setTextFormat(Qt::PlainText);
    progress->setLabel(label);
}

void allowRichText(QWidget *widget)
{
    widget->setProperty(kRichText, true);
    if (auto *box = qobject_cast<QMessageBox *>(widget))
        box->setTextFormat(Qt::RichText);
}

QString plainTip(const QString &text)
{
    if (text.isEmpty())
        return QString();
    return Qt::convertFromPlainText(text, Qt::WhiteSpacePre);
}

} // namespace ceazip::app
