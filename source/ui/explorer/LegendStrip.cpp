/*
 * RepoLift — legend strip implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/explorer/LegendStrip.hpp"

#include "core/Theme.hpp"
#include "ui/explorer/ExplorerStyle.hpp"

#include <QEvent>
#include <QGuiApplication>
#include <QPainter>

namespace rl::explorer {

LegendStrip::LegendStrip(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(46);
}

void LegendStrip::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        update();   // the words are looked up while painting
    }
    QWidget::changeEvent(event);
}

void LegendStrip::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    const QPalette& pal = QGuiApplication::palette();
    painter.setFont(scaledFont(font(), 0.84, QFont::Normal));

    struct Entry {
        QString text;
        QColor color;
        bool hollow;
    };
    const Entry entries[] = {
        {tr("changes"), theme::warning(pal), false},
        {tr("to send"), theme::accent(pal), false},
        {tr("up to date"), theme::success(pal), false},
        {tr("local only"), theme::mix(theme::text(pal), theme::window(pal), 0.45), false},
        {tr("no Git"), theme::subtleText(pal), true},
    };
    const qreal columnWidth = (width() - 24.0) / 3.0;
    for (int index = 0; index < 5; ++index) {
        const qreal x = 16.0 + (index % 3) * columnWidth;
        const qreal y = 13.0 + (index / 3) * 20.0;
        if (entries[index].hollow) {
            painter.setPen(QPen(entries[index].color, 1.4));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QPointF(x + 4, y), 3.6, 3.6);
        } else {
            painter.setPen(Qt::NoPen);
            painter.setBrush(entries[index].color);
            painter.drawEllipse(QPointF(x + 4, y), 4.2, 4.2);
        }
        painter.setPen(theme::subtleText(pal));
        const QRectF textBox(x + 14, y - 9, columnWidth - 14, 18);
        painter.drawText(textBox, Qt::AlignVCenter | Qt::AlignLeft,
                         painter.fontMetrics().elidedText(entries[index].text, Qt::ElideRight,
                                                          static_cast<int>(textBox.width())));
    }
}

} // namespace rl::explorer
