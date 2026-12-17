/*
 * RepoLift — shared look of the Explorer panel.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/explorer/ExplorerStyle.hpp"

#include "core/Theme.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPolygonF>
#include <QStringList>

namespace rl::explorer {

QColor accentInk(const QPalette& palette)
{
    const QColor accent = theme::accent(palette);
    return theme::isDark(palette) ? theme::mix(accent, Qt::white, 0.14) : theme::mix(accent, Qt::black, 0.40);
}

QFont scaledFont(const QFont& base, qreal factor, QFont::Weight weight)
{
    QFont font = base;
    if (base.pointSizeF() > 0) {
        font.setPointSizeF(base.pointSizeF() * factor);
    } else if (base.pixelSize() > 0) {
        font.setPixelSize(qMax(1, qRound(base.pixelSize() * factor)));
    }
    font.setWeight(weight);
    return font;
}

void paintRowBackground(QPainter* painter, const QRectF& rect, bool selected, bool hover, const QPalette& palette)
{
    if (!selected && !hover) {
        return;
    }
    painter->setPen(Qt::NoPen);
    painter->setBrush(selected ? theme::withAlpha(theme::accent(palette), 48) : theme::withAlpha(theme::text(palette), 20));
    painter->drawRoundedRect(rect, 8, 8);
    if (selected) {
        painter->setBrush(theme::accent(palette));
        painter->drawRoundedRect(QRectF(rect.left(), rect.top() + 9, 3.2, rect.height() - 18), 1.6, 1.6);
    }
}

void paintEmblem(QPainter* painter, const QPointF& center, const FolderInfo& info, const QPalette& palette,
                 const QColor& ring)
{
    if (!info.isProject) {
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    painter->setPen(Qt::NoPen);
    painter->setBrush(ring);   // a ring in the colour of the surface separates the emblem from the folder icon
    painter->drawEllipse(center, 6.9, 6.9);

    const QPen glyph(QColor(255, 255, 255), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const auto disc = [&](const QColor& color) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawEllipse(center, 5.3, 5.3);
    };
    const auto arrow = [&](bool up) {
        const qreal direction = up ? -1.0 : 1.0;
        painter->setPen(glyph);
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(QPointF(center.x(), center.y() - direction * 2.3), QPointF(center.x(), center.y() + direction * 2.2));
        painter->drawPolyline(QPolygonF({QPointF(center.x() - 1.9, center.y() + direction * 0.3),
                                         QPointF(center.x(), center.y() + direction * 2.3),
                                         QPointF(center.x() + 1.9, center.y() + direction * 0.3)}));
    };

    if (!info.isRepository()) {
        painter->setPen(QPen(theme::subtleText(palette), 1.5));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(center, 4.2, 4.2);
    } else if (!info.statusKnown) {
        disc(theme::mix(theme::text(palette), theme::window(palette), 0.45));
    } else if (info.changes > 0) {
        disc(theme::warning(palette));
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(255, 255, 255));
        painter->drawEllipse(center, 1.5, 1.5);
    } else if (info.needsPush()) {
        disc(theme::accent(palette));
        arrow(true);
    } else if (info.behind > 0) {
        disc(theme::accent(palette));
        arrow(false);
    } else if (info.git == FolderInfo::Git::WithRemote && info.hasCommits) {
        disc(theme::success(palette));
        painter->setPen(glyph);
        painter->setBrush(Qt::NoBrush);
        painter->drawPolyline(QPolygonF({QPointF(center.x() - 2.2, center.y() + 0.2), QPointF(center.x() - 0.5, center.y() + 1.8),
                                         QPointF(center.x() + 2.4, center.y() - 1.6)}));
    } else {
        disc(theme::mix(theme::text(palette), theme::window(palette), 0.45));   // a repository that has no remote yet
    }
    painter->restore();
}

QList<Pill> pillsFor(const FolderInfo& info, const QPalette& palette)
{
    const QColor warn = theme::warning(palette);
    const QColor good = theme::success(palette);
    const QColor accent = theme::accent(palette);
    const QColor muted = theme::subtleText(palette);
    const QColor mutedFill = theme::withAlpha(theme::text(palette), 22);
    const auto make = [](const QString& text, const QString& tip, const QColor& color, const QColor& fill) {
        return Pill{text, tip, color, fill};
    };

    QList<Pill> pills;
    if (info.statusKnown) {
        if (info.changes > 0) {
            const QString text = QCoreApplication::translate("Explorer", "%n change(s)", nullptr, info.changes);
            const QString tip = QCoreApplication::translate("Explorer", "%n changed or new file(s) - not committed yet",
                                                            nullptr, info.changes);
            pills.append(make(text, tip, warn, theme::withAlpha(warn, 44)));
        }
        if (info.needsPush()) {
            QString text;
            QString tip;
            if (info.ahead > 0) {
                text = QStringLiteral("↑ %1").arg(info.ahead);
                tip = QCoreApplication::translate("Explorer", "%n commit(s) are not on GitHub yet", nullptr, info.ahead);
            } else {
                text = QStringLiteral("↑ ") + QCoreApplication::translate("Explorer", "to send");
                tip = QCoreApplication::translate("Explorer", "This branch has not been sent to GitHub yet");
            }
            pills.append(make(text, tip, accentInk(palette), theme::withAlpha(accent, 46)));
        }
        if (info.behind > 0) {
            const QString tip = QCoreApplication::translate("Explorer", "GitHub has %n commit(s) that you do not have yet",
                                                            nullptr, info.behind);
            pills.append(make(QStringLiteral("↓ %1").arg(info.behind), tip, accentInk(palette),
                              theme::withAlpha(accent, 46)));
        }
    }
    if (!pills.isEmpty()) {
        return pills;
    }

    const QString localOnly = QCoreApplication::translate("Explorer", "local only");
    const QString localOnlyTip = QCoreApplication::translate("Explorer", "The repository has no GitHub address yet");
    if (!info.isRepository()) {
        pills.append(make(QCoreApplication::translate("Explorer", "no Git"),
                          QCoreApplication::translate("Explorer", "This folder is not a git repository yet"), muted,
                          mutedFill));
    } else if (!info.statusKnown) {
        if (info.git == FolderInfo::Git::LocalOnly) {
            pills.append(make(localOnly, localOnlyTip, muted, mutedFill));
        } else {
            pills.append(make(QStringLiteral("Git"),
                              QCoreApplication::translate("Explorer", "A git repository (its state could not be read)"),
                              muted, mutedFill));
        }
    } else if (!info.hasCommits) {
        pills.append(make(QCoreApplication::translate("Explorer", "no commits"),
                          QCoreApplication::translate("Explorer", "The repository has no commits yet"), muted, mutedFill));
    } else if (info.git == FolderInfo::Git::WithRemote) {
        pills.append(make(QCoreApplication::translate("Explorer", "up to date"),
                          QCoreApplication::translate("Explorer", "Everything is on GitHub"), good,
                          theme::withAlpha(good, 38)));
    } else {
        pills.append(make(localOnly, localOnlyTip, muted, mutedFill));
    }
    return pills;
}

QString metaLine(const FolderInfo& info)
{
    QStringList parts;
    if (!info.kind.isEmpty()) {
        parts.append(info.kind);
    }
    if (info.isRepository()) {
        if (info.detached) {
            parts.append(QCoreApplication::translate("Explorer", "detached HEAD"));
        } else if (!info.branch.isEmpty()) {
            parts.append(info.branch);
        }
    }
    if (parts.isEmpty() && info.isRepository()) {
        parts.append(QCoreApplication::translate("Explorer", "Git repository"));
    }
    return parts.join(QStringLiteral(" · "));
}

QString describe(const QString& path, const FolderInfo& info)
{
    QStringList lines{QDir::toNativeSeparators(path)};
    if (!info.known()) {
        return lines.join(QLatin1Char('\n'));
    }
    if (!info.readable) {
        lines.append(QCoreApplication::translate("Explorer", "You have no permission to open this folder."));
        return lines.join(QLatin1Char('\n'));
    }
    if (!info.isProject) {
        return lines.join(QLatin1Char('\n'));
    }
    const QString meta = metaLine(info);
    if (!meta.isEmpty()) {
        lines.append(meta);
    }
    const QList<Pill> pills = pillsFor(info, QGuiApplication::palette());
    for (const Pill& pill : pills) {
        lines.append(pill.toolTip);
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace rl::explorer
