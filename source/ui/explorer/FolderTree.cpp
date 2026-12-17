/*
 * RepoLift — folder tree implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/explorer/FolderTree.hpp"

#include "core/IconProvider.hpp"
#include "core/Theme.hpp"
#include "ui/explorer/ExplorerStyle.hpp"

#include <QFileSystemModel>
#include <QGuiApplication>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QToolTip>

namespace rl::explorer {

// --- FolderTreeView -----------------------------------------------------------------------------------------------

FolderTreeView::FolderTreeView(QWidget* parent)
    : QTreeView(parent)
{
    setObjectName(QStringLiteral("ExplorerTree"));
    setHeaderHidden(true);
    setFrameShape(QFrame::NoFrame);
    setIndentation(20);
    setUniformRowHeights(false);
    setExpandsOnDoubleClick(false);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setMouseTracking(true);
    setAnimated(false);
    setAlternatingRowColors(false);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setDragEnabled(false);   // the Explorer only looks: copying and moving is the job of the file manager
    setAcceptDrops(false);
    setContextMenuPolicy(Qt::CustomContextMenu);
}

bool FolderTreeView::isProject(const QModelIndex& index) const
{
    const auto* files = qobject_cast<const QFileSystemModel*>(model());
    return files != nullptr && m_cache != nullptr && index.isValid() && m_cache->peek(files->filePath(index)).isProject;
}

void FolderTreeView::relayout()
{
    scheduleDelayedItemsLayout();   // coalesced: a burst of answers from the cache is one layout
    viewport()->update();
}

QModelIndex FolderTreeView::rowAt(const QPoint& position) const
{
    const QModelIndex index = indexAt(position);
    // visualRect() starts after the indentation and the expand arrow, so the arrow is "not the row"
    if (!index.isValid() || position.x() < visualRect(index).left()) {
        return {};
    }
    return index;
}

void FolderTreeView::drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const bool selected = selectionModel() != nullptr && selectionModel()->isSelected(index);
    const bool hover = isEnabled() && m_hover.isValid() && index == QModelIndex(m_hover);
    if (selected || hover) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        paintRowBackground(painter, QRectF(option.rect).adjusted(2, 1, -2, -1), selected, hover,
                           QGuiApplication::palette());
        painter->restore();
    }
    QTreeView::drawRow(painter, option, index);
}

void FolderTreeView::drawBranches(QPainter* painter, const QRect& rect, const QModelIndex& index) const
{
    if (!model()->hasChildren(index) || isProject(index)) {
        return;
    }
    constexpr qreal half = 3.6;
    const QPointF center(rect.right() - indentation() / 2.0 + 1.0, rect.center().y() + 0.5);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(theme::subtleText(QGuiApplication::palette()), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    if (isExpanded(index)) {
        painter->drawPolyline(QPolygonF({QPointF(center.x() - half, center.y() - half / 2),
                                         QPointF(center.x(), center.y() + half / 2),
                                         QPointF(center.x() + half, center.y() - half / 2)}));
    } else {
        painter->drawPolyline(QPolygonF({QPointF(center.x() - half / 2, center.y() - half),
                                         QPointF(center.x() + half / 2, center.y()),
                                         QPointF(center.x() - half / 2, center.y() + half)}));
    }
    painter->restore();
}

void FolderTreeView::mousePressEvent(QMouseEvent* event)
{
    const QPoint position = event->position().toPoint();
    m_pressed = event->button() == Qt::LeftButton ? QPersistentModelIndex(rowAt(position)) : QPersistentModelIndex();
    // A project has no expand arrow, so a click where the arrow would be must not expand it either.
    const QModelIndex index = indexAt(position);
    if (index.isValid() && isProject(index) && position.x() < visualRect(index).left()) {
        setCurrentIndex(index);
        event->accept();
        return;
    }
    QTreeView::mousePressEvent(event);
}

void FolderTreeView::mouseReleaseEvent(QMouseEvent* event)
{
    const QModelIndex released = rowAt(event->position().toPoint());
    const QModelIndex pressed = m_pressed;
    m_pressed = QModelIndex();
    QTreeView::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton && released.isValid() && released == pressed) {
        emit rowClicked(released);
    }
}

void FolderTreeView::mouseDoubleClickEvent(QMouseEvent* event)
{
    const QPoint position = event->position().toPoint();
    const QModelIndex index = rowAt(position);
    if (event->button() == Qt::LeftButton && index.isValid()) {
        m_pressed = QModelIndex();   // the release that follows belongs to the double click, not to a new click
        emit rowDoubleClicked(index);
        event->accept();
        return;
    }
    if (isProject(indexAt(position))) {
        event->accept();   // no expand arrow, so nothing to toggle
        return;
    }
    QTreeView::mouseDoubleClickEvent(event);
}

void FolderTreeView::mouseMoveEvent(QMouseEvent* event)
{
    const QModelIndex index = indexAt(event->position().toPoint());
    if (index != QModelIndex(m_hover)) {
        m_hover = index;
        viewport()->update();
    }
    QTreeView::mouseMoveEvent(event);
}

void FolderTreeView::leaveEvent(QEvent* event)
{
    m_hover = QModelIndex();
    viewport()->update();
    QTreeView::leaveEvent(event);
}

bool FolderTreeView::event(QEvent* event)
{
    // F5 is also "refresh this page" for the whole window; while the tree has the focus it refreshes the tree.
    if (event->type() == QEvent::ShortcutOverride) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_F5 && key->modifiers() == Qt::NoModifier) {
            event->accept();
            return true;
        }
    }
    return QTreeView::event(event);
}

void FolderTreeView::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        // Not through "activated": on a desktop with "single click opens" that signal also fires for a mere click.
        if (currentIndex().isValid()) {
            emit rowChosen(currentIndex());
        }
        event->accept();
        return;
    case Qt::Key_F5:
        emit refreshRequested();
        event->accept();
        return;
    case Qt::Key_Right:
    case Qt::Key_Plus:
    case Qt::Key_Asterisk:
        if (isProject(currentIndex())) {
            event->accept();   // a project is a leaf of this tree
            return;
        }
        QTreeView::keyPressEvent(event);
        return;
    default:
        QTreeView::keyPressEvent(event);
    }
}

// --- FolderDelegate -----------------------------------------------------------------------------------------------

FolderDelegate::FolderDelegate(QFileSystemModel* model, FolderInfoCache* cache, QObject* parent)
    : QStyledItemDelegate(parent)
    , m_model(model)
    , m_cache(cache)
{
}

QSize FolderDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex& index) const
{
    // peek(): measuring every row of a long list must not start a probe for each of them
    const FolderInfo info = m_cache->peek(m_model->filePath(index));
    return {0, info.isProject ? kProjectRowHeight : kFolderRowHeight};
}

void FolderDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const QPalette& pal = QGuiApplication::palette();
    const FolderInfo info = m_cache->info(m_model->filePath(index));   // painting a row = it is visible: look at it
    const bool selected = option.state & QStyle::State_Selected;
    const bool dimmed = info.known() && !info.readable;
    const QRect rect = option.rect;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::TextAntialiasing);

    const qreal ratio = painter->device()->devicePixelRatioF();
    constexpr int iconSize = 22;
    const QRect iconRect(rect.left() + 2, rect.center().y() - iconSize / 2, iconSize, iconSize);
    QColor folderColor = theme::mix(theme::text(pal), theme::window(pal), 0.35);
    if (info.isProject) {
        folderColor = theme::accent(pal);
    } else if (dimmed) {
        folderColor = theme::mix(theme::text(pal), theme::window(pal), 0.65);
    }
    painter->drawPixmap(iconRect.topLeft(), icons::tinted(QStringLiteral("folder"), iconSize, ratio, folderColor));
    const QColor surface = theme::card(pal);
    paintEmblem(painter, QPointF(iconRect.right() - 1.0, iconRect.bottom() - 1.0), info, pal,
                selected ? theme::mix(surface, theme::accent(pal), 48.0 / 255.0) : surface);

    const int textLeft = iconRect.right() + 12;
    const int right = rect.right() - 10;
    const QString name = index.data(Qt::DisplayRole).toString();
    QFont nameFont = option.font;
    nameFont.setWeight(selected ? QFont::DemiBold : (info.isProject ? QFont::Medium : QFont::Normal));
    const QFontMetrics nameMetrics(nameFont);
    painter->setFont(nameFont);
    painter->setPen(dimmed ? theme::subtleText(pal) : theme::text(pal));

    if (!info.isProject) {
        const QRect textRect(textLeft, rect.top(), right - textLeft, rect.height());
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                          nameMetrics.elidedText(name, Qt::ElideRight, textRect.width()));
        painter->restore();
        return;
    }

    const QFont metaFont = scaledFont(option.font, 0.84, QFont::Normal);
    const QFont pillFont = scaledFont(option.font, 0.80, QFont::DemiBold);
    const QFontMetrics metaMetrics(metaFont);
    const QFontMetrics pillMetrics(pillFont);
    const int blockHeight = nameMetrics.height() + 3 + metaMetrics.height();
    const int top = rect.top() + (rect.height() - blockHeight) / 2;

    painter->drawText(QRect(textLeft, top, right - textLeft, nameMetrics.height()), Qt::AlignVCenter | Qt::AlignLeft,
                      nameMetrics.elidedText(name, Qt::ElideRight, right - textLeft));

    // second line: kind and branch on the left, status pills on the right
    const int metaTop = top + nameMetrics.height() + 3;
    const int pillHeight = metaMetrics.height() + 2;
    constexpr int minimumMetaWidth = 56;
    int x = right;
    painter->setFont(pillFont);
    const QList<Pill> pills = pillsFor(info, pal);
    for (qsizetype i = pills.size() - 1; i >= 0; --i) {
        const Pill& pill = pills.at(i);
        const int width = pillMetrics.horizontalAdvance(pill.text) + 14;
        if (x - width - textLeft < minimumMetaWidth) {
            break;   // no room: the less important pills (to the left) are left out
        }
        x -= width;
        const QRectF box(x, metaTop + (metaMetrics.height() - pillHeight) / 2.0 + 0.5, width, pillHeight);
        painter->setPen(Qt::NoPen);
        painter->setBrush(pill.background);
        painter->drawRoundedRect(box, pillHeight / 2.0, pillHeight / 2.0);
        painter->setPen(pill.foreground);
        painter->drawText(box, Qt::AlignCenter, pill.text);
        x -= 5;
    }

    painter->setFont(metaFont);
    painter->setPen(theme::subtleText(pal));
    const int metaWidth = qMax(20, x - textLeft - 4);
    painter->drawText(QRect(textLeft, metaTop, metaWidth, metaMetrics.height()), Qt::AlignVCenter | Qt::AlignLeft,
                      metaMetrics.elidedText(metaLine(info), Qt::ElideRight, metaWidth));
    painter->restore();
}

bool FolderDelegate::helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option,
                               const QModelIndex& index)
{
    if (event->type() != QEvent::ToolTip || !index.isValid()) {
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    }
    const QString path = m_model->filePath(index);
    QToolTip::showText(event->globalPos(), describe(path, m_cache->peek(path)), view, option.rect);
    return true;
}

} // namespace rl::explorer
