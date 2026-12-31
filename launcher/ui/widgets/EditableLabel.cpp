// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2026 TheKodeToad <TheKodeToad@proton.me>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "EditableLabel.h"

#include <QBoxLayout>
#include <QEvent>
#include <QKeyEvent>
#include <QSizePolicy>
#include <QtAssert>

EditableLabel::EditableLabel(QWidget* parent) : QWidget(parent), m_edit(new QLineEdit(this))
{
    auto* layout = new QVBoxLayout();
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_edit);
    setLayout(layout);

    m_edit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_edit->setObjectName(QStringLiteral("instanceNameEditor"));
    m_edit->setAccessibleName(tr("Instance name"));
    m_edit->setAlignment(Qt::AlignHCenter);
    m_edit->setStyleSheet(QStringLiteral(
        "QLineEdit#instanceNameEditor { background: transparent; border: 0; padding: 2px 3px; }"
        "QLineEdit#instanceNameEditor:focus { border-bottom: 1px solid palette(highlight); }"));
    m_edit->installEventFilter(this);
}

void EditableLabel::setText(const QString& text)
{
    m_text = text;
    m_edit->setToolTip(QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped()));
    updateDisplayText();
}

void EditableLabel::updateDisplayText()
{
    if (m_editing) {
        m_edit->setText(m_text);
    } else {
        const auto margins = m_edit->textMargins();
        const auto width = qMax(0, m_edit->contentsRect().width() - margins.left() - margins.right() - 8);
        m_edit->setText(m_edit->fontMetrics().elidedText(m_text, Qt::ElideRight, width));
    }
}

bool EditableLabel::eventFilter(QObject* watched, QEvent* event)
{
    Q_ASSERT(watched == m_edit);

    switch (event->type()) {
        case QEvent::FocusIn:
            m_editing = true;
            updateDisplayText();
            m_edit->selectAll();
            return false;
        case QEvent::FocusOut: {
            const auto newText = m_edit->text();
            m_editing = false;
            if (m_text != newText)
                emit textChanged(newText);
            updateDisplayText();
            return false;
        }
        case QEvent::KeyPress: {
            const auto* keyEvent = static_cast<QKeyEvent*>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                m_edit->setText(m_text);
                m_edit->clearFocus();
                return true;
            }
            if (keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Return) {
                m_edit->clearFocus();
                return true;
            }
            return false;
        }
        case QEvent::Resize:
        case QEvent::StyleChange:
        case QEvent::FontChange:
            if (!m_editing)
                updateDisplayText();
            return false;
        default:
            return QWidget::eventFilter(watched, event);
    }
}
