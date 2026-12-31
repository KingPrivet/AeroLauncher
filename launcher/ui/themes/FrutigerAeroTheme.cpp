// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Aero Launcher - Frutiger Aero Fork of Prism Launcher
 *  Copyright (C) 2026 Aero Launcher Contributors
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
#include "FrutigerAeroTheme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QEasingCurve>
#include <QEvent>
#include <QHash>
#include <QLinearGradient>
#include <QObject>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QStyleFactory>
#include <QStyleOption>
#include <QToolButton>
#include <QVariantAnimation>
#include <QWidget>

#include "Application.h"
#include "HintOverrideProxyStyle.h"

namespace {

class AeroGlassStyle : public HintOverrideProxyStyle {
   public:
    explicit AeroGlassStyle(QStyle* style) : HintOverrideProxyStyle(style) {}

    void polish(QWidget* widget) override
    {
        HintOverrideProxyStyle::polish(widget);
        if (isAnimatedWidget(widget)) {
            widget->setAttribute(Qt::WA_Hover, true);
            widget->installEventFilter(this);
        }
    }

    void unpolish(QWidget* widget) override
    {
        if (isAnimatedWidget(widget)) {
            widget->removeEventFilter(this);
            if (auto it = m_anims.find(widget); it != m_anims.end()) {
                if (it.value()) {
                    it.value()->stop();
                    it.value()->deleteLater();
                }
                m_anims.erase(it);
            }
            m_progress.remove(widget);
        }
        HintOverrideProxyStyle::unpolish(widget);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        auto* widget = qobject_cast<QWidget*>(watched);
        if (!widget || !widget->isEnabled()) {
            return HintOverrideProxyStyle::eventFilter(watched, event);
        }

        switch (event->type()) {
            case QEvent::HoverEnter:
            case QEvent::Enter:
                startTransition(widget, 1.0, 150);
                break;
            case QEvent::HoverLeave:
            case QEvent::Leave:
                startTransition(widget, 0.0, 220);
                break;
            case QEvent::MouseButtonPress:
                startTransition(widget, 0.35, 70);
                break;
            case QEvent::MouseButtonRelease:
                startTransition(widget, widget->underMouse() ? 1.0 : 0.0, 160);
                break;
            case QEvent::Destroy:
                m_progress.remove(widget);
                m_anims.remove(widget);
                break;
            default:
                break;
        }
        return HintOverrideProxyStyle::eventFilter(watched, event);
    }

    void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override
    {
        HintOverrideProxyStyle::drawControl(element, option, painter, widget);
        if (!widget || !painter) {
            return;
        }
        if (element == CE_PushButton || element == CE_CheckBox || element == CE_RadioButton) {
            qreal t = m_progress.value(widget, 0.0);
            if (t > 0.01 && option) {
                paintAeroGlow(painter, option->rect, t, element == CE_PushButton ? 8.0 : 6.0);
            }
        }
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* painter,
                            const QWidget* widget) const override
    {
        HintOverrideProxyStyle::drawComplexControl(control, option, painter, widget);
        if (!widget || !painter) {
            return;
        }
        if (control == CC_ToolButton || control == CC_ComboBox) {
            qreal t = m_progress.value(widget, 0.0);
            if (t > 0.01 && option) {
                paintAeroGlow(painter, option->rect, t, 7.0);
            }
        }
    }

   private:
    static bool isAnimatedWidget(const QWidget* w)
    {
        return qobject_cast<const QPushButton*>(w) || qobject_cast<const QToolButton*>(w) ||
               qobject_cast<const QCheckBox*>(w) || qobject_cast<const QRadioButton*>(w) ||
               qobject_cast<const QComboBox*>(w);
    }

    void startTransition(QWidget* widget, qreal target, int durationMs)
    {
        qreal current = m_progress.value(widget, 0.0);
        if (qFuzzyCompare(current, target)) {
            return;
        }

        QPointer<QVariantAnimation> anim = m_anims.value(widget);
        if (!anim) {
            anim = new QVariantAnimation(widget);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            QPointer<QWidget> safeWidget(widget);
            QObject::connect(anim, &QVariantAnimation::valueChanged, this, [this, safeWidget](const QVariant& value) {
                if (!safeWidget) {
                    return;
                }
                m_progress[safeWidget.data()] = value.toReal();
                safeWidget->update();
            });
            m_anims.insert(widget, anim);
        }

        anim->stop();
        anim->setDuration(durationMs);
        anim->setStartValue(current);
        anim->setEndValue(target);
        anim->start();
    }

    static void paintAeroGlow(QPainter* painter, const QRect& rect, qreal intensity, qreal radius)
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        QRectF r = QRectF(rect).adjusted(1.0, 1.0, -1.0, -1.0);
        QPainterPath clip;
        clip.addRoundedRect(r, radius, radius);
        painter->setClipPath(clip);

        // Soft Frutiger Aero top specular sheen
        QRectF topHalf(r.left(), r.top(), r.width(), r.height() * 0.52);
        QLinearGradient sheen(topHalf.topLeft(), topHalf.bottomLeft());
        sheen.setColorAt(0.0, QColor(255, 255, 255, static_cast<int>(68 * intensity)));
        sheen.setColorAt(1.0, QColor(210, 250, 255, static_cast<int>(18 * intensity)));
        painter->fillRect(topHalf, sheen);

        // Luminous aqua-emerald rim pulse
        QPen glowPen(QColor(34, 198, 232, static_cast<int>(120 * intensity)), 1.3);
        painter->setPen(glowPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(r, radius, radius);

        painter->restore();
    }

    mutable QHash<const QWidget*, qreal> m_progress;
    mutable QHash<const QWidget*, QPointer<QVariantAnimation>> m_anims;
};

}  // namespace

QString FrutigerAeroTheme::id()
{
    return QStringLiteral("frutiger_aero");
}

QString FrutigerAeroTheme::name()
{
    return QObject::tr("Frutiger Aero");
}

QString FrutigerAeroTheme::tooltip()
{
    return QObject::tr("Glossy sky-blue and emerald glass theme inspired by the classic Frutiger Aero aesthetic.");
}

QPalette FrutigerAeroTheme::colorScheme()
{
    QPalette aero;
    aero.setColor(QPalette::Window, QColor(228, 244, 252));
    aero.setColor(QPalette::WindowText, QColor(12, 43, 68));
    aero.setColor(QPalette::Base, QColor(246, 252, 255));
    aero.setColor(QPalette::AlternateBase, QColor(224, 244, 252));
    aero.setColor(QPalette::ToolTipBase, QColor(236, 249, 255));
    aero.setColor(QPalette::ToolTipText, QColor(12, 43, 68));
    aero.setColor(QPalette::Text, QColor(12, 43, 68));
    aero.setColor(QPalette::Button, QColor(220, 242, 252));
    aero.setColor(QPalette::ButtonText, QColor(11, 46, 74));
    aero.setColor(QPalette::BrightText, QColor(255, 255, 255));
    aero.setColor(QPalette::Link, QColor(0, 122, 204));
    aero.setColor(QPalette::LinkVisited, QColor(0, 148, 136));
    aero.setColor(QPalette::Highlight, QColor(34, 166, 242));
    aero.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    aero.setColor(QPalette::Light, QColor(255, 255, 255));
    aero.setColor(QPalette::Midlight, QColor(200, 234, 250));
    aero.setColor(QPalette::Mid, QColor(138, 198, 228));
    aero.setColor(QPalette::Dark, QColor(88, 156, 196));
    return fadeInactive(aero, fadeAmount(), fadeColor());
}

double FrutigerAeroTheme::fadeAmount()
{
    return 0.45;
}

QColor FrutigerAeroTheme::fadeColor()
{
    return QColor(224, 244, 252);
}

bool FrutigerAeroTheme::hasStyleSheet()
{
    return true;
}

void FrutigerAeroTheme::apply(bool)
{
    APPLICATION->setStyleSheet(QString());
    QApplication::setStyle(new AeroGlassStyle(QStyleFactory::create(qtTheme())));
    QApplication::setPalette(colorScheme());
    APPLICATION->setStyleSheet(appStyleSheet());
    QDir::setSearchPaths("theme", searchPaths());
}

QString FrutigerAeroTheme::appStyleSheet()
{
    // Append separately to stay below MSVC's individual string literal limit.
    QString styleSheet = QStringLiteral(R"QSS(
/* ==========================================================================
   Aero Launcher - Frutiger Aero Glossy Glass Theme
   ========================================================================== */

QMainWindow, QDialog, QWizard {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0.25, y2: 1,
        stop: 0.00 #EDF9FF,
        stop: 0.45 #D6F0FC,
        stop: 0.80 #CCF3F2,
        stop: 1.00 #DCF8EC
    );
    color: #0C2B44;
}

QWidget {
    color: #0C2B44;
    selection-background-color: #24A0ED;
    selection-color: #FFFFFF;
}

/* --- Glossy Aero Menu Bar --- */
QMenuBar {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FAFEFF,
        stop: 0.48 #DCF2FD,
        stop: 0.50 #BFE6FA,
        stop: 1.00 #DAF5FB
    );
    border-bottom: 1px solid #7CC2E8;
    padding: 2px 6px;
}

QMenuBar::item {
    background: transparent;
    padding: 4px 10px;
    border-radius: 6px;
}

QMenuBar::item:selected {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.48 #BFE9FF,
        stop: 0.50 #7AD2FA,
        stop: 1.00 #B8F0FA
    );
    border: 1px solid #48B0E6;
}

/* --- Floating Glass Popup Menus --- */
QMenu {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 rgba(250, 254, 255, 245),
        stop: 1.00 rgba(226, 245, 253, 245)
    );
    border: 1px solid #6FBBE2;
    border-radius: 8px;
    padding: 5px;
}

QMenu::item {
    padding: 6px 24px 6px 14px;
    border-radius: 6px;
    margin: 1px 2px;
}

QMenu::item:selected {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #9CE4FF,
        stop: 0.48 #3EB8F4,
        stop: 0.50 #1A9EE8,
        stop: 1.00 #3CD2C8
    );
    color: #FFFFFF;
}

QMenu::right-arrow {
    image: url(:/aero_arrow_right.svg);
    width: 10px;
    height: 10px;
}

QMenu::separator {
    height: 1px;
    background: #A9DBF0;
    margin: 4px 8px;
}

/* --- Glossy Aero ToolBar --- */
QToolBar {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #F8FDFF,
        stop: 0.47 #D4EEFC,
        stop: 0.50 #B4E2F9,
        stop: 1.00 #D9F5FA
    );
    border: 1px solid #7EC4E8;
    border-radius: 6px;
    spacing: 4px;
    padding: 4px 6px;
}

QToolBar::separator {
    width: 1px;
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 rgba(255, 255, 255, 0),
        stop: 0.50 #6EB8DF,
        stop: 1.00 rgba(255, 255, 255, 0)
    );
    margin: 4px 4px;
}

QToolButton {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 rgba(255, 255, 255, 185),
        stop: 0.48 rgba(225, 245, 255, 145),
        stop: 0.50 rgba(188, 232, 252, 145),
        stop: 1.00 rgba(226, 249, 252, 175)
    );
    border: 1px solid rgba(112, 188, 228, 160);
    border-radius: 7px;
    padding: 2px 6px;
    color: #0B2E4A;
}

QToolButton[popupMode="1"] {
    padding-right: 20px;
}

QToolButton::menu-button {
    width: 18px;
    border-left: 1px solid rgba(112, 188, 228, 165);
    border-top-right-radius: 6px;
    border-bottom-right-radius: 6px;
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 rgba(255, 255, 255, 200),
        stop: 0.48 rgba(218, 242, 254, 170),
        stop: 0.50 rgba(176, 226, 250, 175),
        stop: 1.00 rgba(216, 246, 252, 195)
    );
}

QToolButton::menu-button:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.46 #D5F5FF,
        stop: 0.50 #86DAFA,
        stop: 1.00 #B8F5EA
    );
}

QToolButton::menu-button:pressed {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #79D2FA,
        stop: 0.50 #1A96E0,
        stop: 1.00 #35CBBF
    );
}

QToolButton::menu-arrow {
    image: url(:/aero_arrow_down.svg);
    width: 10px;
    height: 10px;
}

QToolButton::menu-indicator {
    image: url(:/aero_arrow_down.svg);
    subcontrol-origin: padding;
    subcontrol-position: right center;
    right: 4px;
    width: 10px;
    height: 10px;
}

QToolButton:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.46 #D5F5FF,
        stop: 0.50 #86DAFA,
        stop: 1.00 #B8F5EA
    );
    border: 1px solid #26A6E8;
}

QToolButton:pressed, QToolButton:checked {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #79D2FA,
        stop: 0.48 #2BA8EB,
        stop: 0.50 #1590DC,
        stop: 1.00 #35CBBF
    );
    border: 1px solid #0F7AC0;
    color: #FFFFFF;
}
)QSS");
    styleSheet.append(QStringLiteral(R"QSS(
/* --- Signature Frutiger Aero Glossy Gel Buttons --- */
QPushButton {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.46 #E2F5FE,
        stop: 0.50 #B8E4FA,
        stop: 0.92 #D4F4FB,
        stop: 1.00 #EFFCFF
    );
    border: 1px solid #63B3DE;
    border-radius: 8px;
    padding: 5px 14px;
    color: #0B2E4A;
    font-weight: 500;
    min-height: 20px;
}

QPushButton:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.45 #D6F9F3,
        stop: 0.50 #80E2D4,
        stop: 0.92 #B4F4E6,
        stop: 1.00 #E8FFF9
    );
    border: 1px solid #1CA8A0;
    color: #063547;
}

QPushButton:pressed {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #6BCBF7,
        stop: 0.48 #249CE2,
        stop: 0.50 #1385CF,
        stop: 1.00 #39C8BF
    );
    border: 1px solid #0D6EB0;
    color: #FFFFFF;
}

QPushButton:default {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #DCFFEE,
        stop: 0.45 #6CE3A8,
        stop: 0.50 #1EC47A,
        stop: 0.92 #49DC9B,
        stop: 1.00 #8CF2C4
    );
    border: 1px solid #149A60;
    color: #FFFFFF;
    font-weight: 600;
}

QPushButton:default:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #ECFFF5,
        stop: 0.45 #80EDBA,
        stop: 0.50 #24D488,
        stop: 1.00 #7EF2C2
    );
    border: 1px solid #0E8550;
}

QPushButton:disabled {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #F2F9FC,
        stop: 1.00 #DDEEF6
    );
    border: 1px solid #B0D4E6;
    color: #6B94AD;
}

/* --- Glass Input Fields, ComboBoxes & SpinBoxes --- */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QTextEdit, QPlainTextEdit {
    background: rgba(255, 255, 255, 232);
    border: 1px solid #82C3E4;
    border-radius: 7px;
    padding: 4px 8px;
    color: #0C2B44;
}

QComboBox {
    padding-right: 26px;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QTextEdit:focus, QPlainTextEdit:focus {
    background: #FFFFFF;
    border: 1.5px solid #1DA1F2;
}

QComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: top right;
    width: 22px;
    border-left: 1px solid #9AD0EC;
    border-top-right-radius: 6px;
    border-bottom-right-radius: 6px;
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.48 #D8F1FD,
        stop: 0.50 #B4E2F9,
        stop: 1.00 #D9F5FA
    );
}

QComboBox::drop-down:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.48 #CCF5F0,
        stop: 0.50 #86E0D6,
        stop: 1.00 #BDF5EC
    );
}

QComboBox::down-arrow {
    image: url(:/aero_arrow_down.svg);
    width: 11px;
    height: 11px;
}

QSpinBox::up-button, QDoubleSpinBox::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 18px;
    border-left: 1px solid #9AD0EC;
    border-bottom: 1px solid #9AD0EC;
    border-top-right-radius: 6px;
    background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1, stop: 0 #FFFFFF, stop: 1 #CBEBFA);
}

QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    width: 18px;
    border-left: 1px solid #9AD0EC;
    border-bottom-right-radius: 6px;
    background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1, stop: 0 #E0F5FE, stop: 1 #B8E3F9);
}

QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
    image: url(:/aero_arrow_up.svg);
    width: 9px;
    height: 9px;
}

QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
    image: url(:/aero_arrow_down.svg);
    width: 9px;
    height: 9px;
}

QComboBox QAbstractItemView {
    background: #F4FBFF;
    border: 1px solid #6FBBE2;
    border-radius: 6px;
    selection-background-color: #24A0ED;
    selection-color: #FFFFFF;
}
)QSS"));
    styleSheet.append(QStringLiteral(R"QSS(
/* --- Frosty Glass Instance Views, Lists, Trees & Tables --- */
QListView, QTreeView, QTableView {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 rgba(252, 254, 255, 232),
        stop: 0.70 rgba(238, 249, 255, 224),
        stop: 1.00 rgba(226, 248, 246, 224)
    );
    alternate-background-color: rgba(218, 242, 253, 140);
    border: 1px solid #82C5E6;
    border-radius: 10px;
    padding: 4px;
    outline: none;
}

QListView::item {
    border-radius: 7px;
    padding: 3px 5px;
}

/* Keep table/tree rows seamlessly connected across columns */
QTreeView::item, QTableView::item {
    border-radius: 0px;
    padding: 3px 5px;
}

QListView::item:hover, QTreeView::item:hover, QTableView::item:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 rgba(224, 248, 255, 220),
        stop: 1.00 rgba(178, 234, 252, 200)
    );
}

QListView::item:selected, QTreeView::item:selected, QTableView::item:selected {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #8CE0FF,
        stop: 0.48 #30B0F2,
        stop: 0.50 #1896E2,
        stop: 1.00 #35C9C8
    );
    color: #FFFFFF;
}

QHeaderView::section {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.48 #DBF2FD,
        stop: 0.50 #BCE4F9,
        stop: 1.00 #DDF6FB
    );
    border: none;
    border-right: 1px solid #8ECAE8;
    border-bottom: 1px solid #8ECAE8;
    padding: 5px 8px;
    font-weight: 600;
    color: #0D3554;
}

/* --- Glass Tabs --- */
QTabWidget::pane {
    background: rgba(246, 252, 255, 218);
    border: 1px solid #7EC3E6;
    border-radius: 9px;
    top: -1px;
}

QTabBar::tab {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #EDF9FF,
        stop: 0.50 #CBE9FA,
        stop: 1.00 #B8E1F7
    );
    border: 1px solid #82C2E4;
    border-bottom: none;
    border-top-left-radius: 8px;
    border-top-right-radius: 8px;
    padding: 6px 14px;
    margin-right: 3px;
    color: #164466;
}

QTabBar::tab:selected {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.48 #E0F5FF,
        stop: 0.50 #C2EBFC,
        stop: 1.00 #F2FBFF
    );
    border: 1px solid #3AA6E2;
    border-bottom: 1px solid #F2FBFF;
    color: #082B47;
    font-weight: 600;
}

QTabBar::tab:hover:!selected {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 0.50 #C8F4EE,
        stop: 1.00 #A8EBE3
    );
}

/* --- Glass GroupBox Cards --- */
QGroupBox {
    background: rgba(248, 253, 255, 195);
    border: 1px solid #88C8E8;
    border-radius: 10px;
    margin-top: 12px;
    padding: 10px 8px 8px 8px;
    font-weight: 600;
    color: #0B3A5E;
}

QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 12px;
    padding: 0 6px;
    background: qlineargradient(
        x1: 0, y1: 0, x2: 1, y2: 0,
        stop: 0.00 #E8F8FF,
        stop: 1.00 #DCF8F2
    );
    border-radius: 4px;
}

/* --- Iconic Vista / 7 Emerald Liquid Progress Bar --- */
QProgressBar {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #DCEFF9,
        stop: 0.50 #EFF9FE,
        stop: 1.00 #FFFFFF
    );
    border: 1px solid #6FBBE2;
    border-radius: 8px;
    text-align: center;
    color: #08304A;
    font-weight: 600;
    min-height: 18px;
}

QProgressBar::chunk {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #C8FFE0,
        stop: 0.45 #52E595,
        stop: 0.50 #15BF63,
        stop: 0.90 #36DC85,
        stop: 1.00 #7FF5B5
    );
    border-radius: 7px;
}
)QSS"));
    styleSheet.append(QStringLiteral(R"QSS(
/* --- Glossy Aero Pill ScrollBars --- */
QScrollBar:vertical {
    background: rgba(210, 238, 252, 130);
    width: 12px;
    margin: 2px;
    border-radius: 6px;
}

QScrollBar::handle:vertical {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 1, y2: 0,
        stop: 0.00 #BDE8FC,
        stop: 0.48 #69C4F2,
        stop: 0.52 #46B2EB,
        stop: 1.00 #9CE0F8
    );
    border: 1px solid #45A9DE;
    border-radius: 5px;
    min-height: 28px;
}

QScrollBar::handle:vertical:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 1, y2: 0,
        stop: 0.00 #9EF5DF,
        stop: 0.50 #2CC7B8,
        stop: 1.00 #7AECE2
    );
    border: 1px solid #1BA89C;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: none;
    border: none;
    height: 0px;
}

QScrollBar:horizontal {
    background: rgba(210, 238, 252, 130);
    height: 12px;
    margin: 2px;
    border-radius: 6px;
}

QScrollBar::handle:horizontal {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #BDE8FC,
        stop: 0.48 #69C4F2,
        stop: 0.52 #46B2EB,
        stop: 1.00 #9CE0F8
    );
    border: 1px solid #45A9DE;
    border-radius: 5px;
    min-width: 28px;
}

QScrollBar::handle:horizontal:hover {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #9EF5DF,
        stop: 0.50 #2CC7B8,
        stop: 1.00 #7AECE2
    );
    border: 1px solid #1BA89C;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: none;
    border: none;
    width: 0px;
}

/* --- Glossy Checkboxes, Radio Buttons & Table/Tree Indicators --- */
QCheckBox::indicator, QRadioButton::indicator,
QTreeView::indicator, QTableView::indicator, QListView::indicator {
    width: 16px;
    height: 16px;
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 1.00 #D6EFFC
    );
    border: 1px solid #64B2DC;
}

QCheckBox::indicator, QTreeView::indicator, QTableView::indicator, QListView::indicator {
    border-radius: 4px;
}

QRadioButton::indicator {
    border-radius: 8px;
}

QCheckBox::indicator:hover, QRadioButton::indicator:hover,
QTreeView::indicator:hover, QTableView::indicator:hover, QListView::indicator:hover {
    border: 1px solid #1CA3E8;
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 1.00 #BFEAFD
    );
}

QCheckBox::indicator:checked,
QTreeView::indicator:checked, QTableView::indicator:checked, QListView::indicator:checked {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #A6FFCE,
        stop: 0.48 #35D488,
        stop: 0.50 #12B56C,
        stop: 1.00 #4AE6A2
    );
    border: 1px solid #0E8F56;
    image: url(:/aero_check.svg);
}

QCheckBox::indicator:indeterminate,
QTreeView::indicator:indeterminate, QTableView::indicator:indeterminate, QListView::indicator:indeterminate {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #A6FFCE,
        stop: 0.48 #35D488,
        stop: 0.50 #12B56C,
        stop: 1.00 #4AE6A2
    );
    border: 1px solid #0E8F56;
    image: url(:/aero_indeterminate.svg);
}

QRadioButton::indicator:checked {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #A6FFCE,
        stop: 0.48 #35D488,
        stop: 0.50 #12B56C,
        stop: 1.00 #4AE6A2
    );
    border: 1px solid #0E8F56;
    image: url(:/aero_radio_dot.svg);
}

/* --- Status Bar & ToolTips --- */
QStatusBar {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #E4F5FE,
        stop: 1.00 #C6E9FA
    );
    border-top: 1px solid #84C6E8;
    color: #0E3756;
}

QToolTip {
    background: qlineargradient(
        x1: 0, y1: 0, x2: 0, y2: 1,
        stop: 0.00 #FFFFFF,
        stop: 1.00 #D6F1FC
    );
    border: 1px solid #4EB0E2;
    border-radius: 6px;
    padding: 4px 8px;
    color: #0B2E4A;
}

QSplitter::handle {
    background: rgba(126, 196, 232, 110);
    border-radius: 2px;
}

QSplitter::handle:hover {
    background: #2AA9EB;
}
)QSS"));
    return styleSheet;
}
