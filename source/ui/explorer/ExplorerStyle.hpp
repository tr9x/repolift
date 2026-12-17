/*
 * RepoLift — shared look of the Explorer panel: row backgrounds, the git-state emblem on a folder icon and the
 * small status "pills" next to a project.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include "core/FolderProbe.hpp"

#include <QColor>
#include <QFont>
#include <QList>
#include <QPalette>
#include <QPointF>
#include <QRectF>
#include <QString>

class QPainter;

namespace rl::explorer {

inline constexpr int kProjectRowHeight = 48;
inline constexpr int kFolderRowHeight = 34;
inline constexpr int kPlaceRowHeight = 32;

/// The accent colour, darkened (light theme) or lightened (dark theme) so that it stays readable as small text on
/// its own tint.
[[nodiscard]] QColor accentInk(const QPalette& palette);

[[nodiscard]] QFont scaledFont(const QFont& base, qreal factor, QFont::Weight weight);

/// Rounded highlight of a selected or hovered row (selected rows also get the accent bar on the left).
void paintRowBackground(QPainter* painter, const QRectF& rect, bool selected, bool hover, const QPalette& palette);

/// The status disc in the corner of a project's folder icon: a shape *and* a colour, so it can be told apart without
/// seeing colours (amber dot = changes, blue arrow = to send / to download, green tick = up to date, grey disc =
/// only on this computer, hollow ring = no git).
void paintEmblem(QPainter* painter, const QPointF& center, const FolderInfo& info, const QPalette& palette,
                 const QColor& ring);

struct Pill {
    QString text;
    QString toolTip;
    QColor foreground;
    QColor background;
};

/// The status words shown to the right of a project ("3 changes", "↑ 2", "up to date", "no Git" ...).
[[nodiscard]] QList<Pill> pillsFor(const FolderInfo& info, const QPalette& palette);

/// "Python · main": what the project is and which branch is checked out (empty for a plain folder).
[[nodiscard]] QString metaLine(const FolderInfo& info);

/// The tooltip of a row: path, kind, branch and what the state means in words.
[[nodiscard]] QString describe(const QString& path, const FolderInfo& info);

} // namespace rl::explorer
