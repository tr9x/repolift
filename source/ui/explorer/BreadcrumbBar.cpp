/*
 * RepoLift — breadcrumb bar implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/explorer/BreadcrumbBar.hpp"

#include "core/Theme.hpp"
#include "ui/explorer/ExplorerStyle.hpp"

#include <QDir>
#include <QEvent>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QStringList>

namespace rl::explorer {

namespace {

constexpr qreal kPadding = 7.0;      // inside a segment, left and right of its text
constexpr qreal kChevron = 13.0;     // the "›" between two segments
constexpr qreal kMargin = 5.0;       // around the whole bar
constexpr qreal kMoreWidth = 24.0;   // the "…" button

} // namespace

BreadcrumbBar::BreadcrumbBar(QWidget* parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setFixedHeight(32);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void BreadcrumbBar::setPath(const QString& path, const QString& homePath)
{
    m_segments.clear();
    const QString clean = QDir::cleanPath(path);
    QString current;
    if (!homePath.isEmpty() && (clean == homePath || clean.startsWith(homePath + QLatin1Char('/')))) {
        m_segments.append({QStringLiteral("~"), homePath, {}, false});
        current = homePath;
        const QStringList parts = clean.mid(homePath.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            current += QLatin1Char('/') + part;
            m_segments.append({part, current, {}, false});
        }
    } else {
        m_segments.append({QStringLiteral("/"), QStringLiteral("/"), {}, false});
        const QStringList parts = clean.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            current += QLatin1Char('/') + part;
            m_segments.append({part, current, {}, false});
        }
    }
    layoutSegments();
    update();
}

QStringList BreadcrumbBar::segmentPaths() const
{
    QStringList paths;
    for (const Segment& segment : m_segments) {
        paths.append(segment.path);
    }
    return paths;
}

QStringList BreadcrumbBar::segmentTexts() const
{
    QStringList texts;
    for (const Segment& segment : m_segments) {
        texts.append(segment.text);
    }
    return texts;
}

void BreadcrumbBar::layoutSegments()
{
    if (m_segments.isEmpty()) {
        return;
    }
    const QFontMetricsF normalMetrics(scaledFont(font(), 0.95, QFont::Normal));
    const QFontMetricsF strongMetrics(scaledFont(font(), 0.95, QFont::DemiBold));

    const int last = static_cast<int>(m_segments.size()) - 1;
    const auto widthOf = [&](int index) {
        const QFontMetricsF& metrics = index == last ? strongMetrics : normalMetrics;
        return metrics.horizontalAdvance(m_segments.at(index).text) + 2 * kPadding;
    };

    // The current folder always stays; parents are added from the right while they fit.
    const qreal available = width() - 2 * kMargin;
    int first = last;
    qreal used = widthOf(last);
    while (first > 0) {
        const qreal next = widthOf(first - 1) + kChevron;
        const qreal reserve = first - 1 > 0 ? kMoreWidth + kChevron : 0.0;
        if (used + next + reserve > available) {
            break;
        }
        used += next;
        --first;
    }

    qreal x = kMargin;
    if (first > 0) {
        x += kMoreWidth + kChevron;
    }
    for (int index = 0; index < m_segments.size(); ++index) {
        Segment& segment = m_segments[index];
        segment.visible = index >= first;
        if (segment.visible) {
            segment.rect = QRectF(x, 4, widthOf(index), height() - 8);
            x += widthOf(index) + kChevron;
        }
    }
}

int BreadcrumbBar::firstVisible() const
{
    for (int index = 0; index < m_segments.size(); ++index) {
        if (m_segments.at(index).visible) {
            return index;
        }
    }
    return 0;
}

int BreadcrumbBar::segmentAt(const QPointF& position) const
{
    for (int index = 0; index < m_segments.size(); ++index) {
        if (m_segments.at(index).visible && m_segments.at(index).rect.contains(position)) {
            return index;
        }
    }
    if (firstVisible() > 0 && QRectF(kMargin, 4, kMoreWidth, height() - 8).contains(position)) {
        return kMoreButton;
    }
    return -1;
}

void BreadcrumbBar::resizeEvent(QResizeEvent* event)
{
    layoutSegments();
    QWidget::resizeEvent(event);
}

void BreadcrumbBar::mouseMoveEvent(QMouseEvent* event)
{
    const int hover = segmentAt(event->position());
    if (hover != m_hover) {
        m_hover = hover;
        setCursor(hover == -1 ? Qt::IBeamCursor : Qt::PointingHandCursor);   // the empty part is for typing a path
        update();
    }
}

void BreadcrumbBar::leaveEvent(QEvent* event)
{
    m_hover = -1;
    update();
    QWidget::leaveEvent(event);
}

void BreadcrumbBar::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::FontChange || event->type() == QEvent::ApplicationPaletteChange) {
        layoutSegments();
        update();
    }
    QWidget::changeEvent(event);
}

void BreadcrumbBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const int index = segmentAt(event->position());
    if (index >= 0) {
        const QString path = m_segments.at(index).path;   // a copy: the slot rebuilds the segments
        emit segmentClicked(path);
    } else if (index == kMoreButton) {
        // the folder just above the first segment that is shown
        const QString path = m_segments.at(qMax(0, firstVisible() - 1)).path;
        emit segmentClicked(path);
    } else {
        emit editRequested();
    }
}

void BreadcrumbBar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    const QPalette& pal = QGuiApplication::palette();

    painter.setPen(theme::borderStrong(pal));
    painter.setBrush(theme::input(pal));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);

    const QFont normal = scaledFont(font(), 0.95, QFont::Normal);
    const QFont strong = scaledFont(font(), 0.95, QFont::DemiBold);
    const int last = static_cast<int>(m_segments.size()) - 1;
    const QPen chevronPen(theme::mix(theme::window(pal), theme::text(pal), 0.42), 1.4, Qt::SolidLine, Qt::RoundCap,
                          Qt::RoundJoin);
    const auto drawChevron = [&](qreal x) {
        const qreal cy = height() / 2.0;
        painter.setPen(chevronPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawPolyline(QPolygonF({QPointF(x - 1.8, cy - 3.4), QPointF(x + 1.8, cy), QPointF(x - 1.8, cy + 3.4)}));
    };

    if (firstVisible() > 0) {
        const QRectF box(kMargin, 4, kMoreWidth, height() - 8);
        if (m_hover == kMoreButton) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(theme::withAlpha(theme::text(pal), 24));
            painter.drawRoundedRect(box, 6, 6);
        }
        painter.setFont(normal);
        painter.setPen(theme::subtleText(pal));
        painter.drawText(box, Qt::AlignCenter, QStringLiteral("…"));
        drawChevron(box.right() + 6.5);
    }

    for (int index = 0; index < m_segments.size(); ++index) {
        const Segment& segment = m_segments.at(index);
        if (!segment.visible) {
            continue;
        }
        if (m_hover == index) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(theme::withAlpha(theme::text(pal), 24));
            painter.drawRoundedRect(segment.rect, 6, 6);
        }
        painter.setFont(index == last ? strong : normal);
        painter.setPen(index == last || m_hover == index ? theme::text(pal) : theme::subtleText(pal));
        painter.drawText(segment.rect, Qt::AlignCenter, segment.text);
        if (index < last) {
            drawChevron(segment.rect.right() + 6.5);
        }
    }
}

} // namespace rl::explorer
