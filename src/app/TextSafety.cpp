// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: names and comments from archives shown as text, never as HTML
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/TextSafety.h"

#include <QApplication>
#include <QEvent>
#include <QLabel>
#include <QMessageBox>
#include <QVariant>

namespace ceazip::app {

namespace {

constexpr const char *kRichText = "ceazipRichText";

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
            auto *box = qobject_cast<QMessageBox *>(watched);
            if (box && !box->property(kRichText).toBool()) {
                box->setTextFormat(Qt::PlainText);
                if (auto *informative = box->findChild<QLabel *>(QStringLiteral("qt_msgbox_informativelabel")))
                    informative->setTextFormat(Qt::PlainText);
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
