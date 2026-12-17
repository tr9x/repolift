/*
 * RepoLift — the folder tree of the Explorer: a read-only file system tree whose rows show what a folder is
 * (project kind, branch, git state) next to its name.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include "core/FolderProbe.hpp"

#include <QModelIndex>
#include <QPersistentModelIndex>
#include <QStyledItemDelegate>
#include <QTreeView>

class QFileSystemModel;

namespace rl::explorer {

/// The tree reports the user's intent through its own signals and never through `clicked` / `doubleClicked` /
/// `activated`: those differ between Qt versions and desktop settings (a "single click opens" desktop turns every
/// click into `activated`, and a double click emits `clicked` twice).
class FolderTreeView : public QTreeView {
    Q_OBJECT
public:
    explicit FolderTreeView(QWidget* parent = nullptr);

    /// Folders the cache knows to be projects get no expand arrow: a project is opened, not browsed.
    void setInfoCache(const FolderInfoCache* cache) { m_cache = cache; }

    [[nodiscard]] bool isProject(const QModelIndex& index) const;

    /// Row heights depend on what the cache knows: call this after the cache learned something.
    void relayout();

signals:
    /// A row (not its expand arrow) was clicked with the left mouse button.
    void rowClicked(const QModelIndex& index);
    /// A row was double-clicked.
    void rowDoubleClicked(const QModelIndex& index);
    /// Enter was pressed on the current row.
    void rowChosen(const QModelIndex& index);
    /// F5 was pressed while the tree has the focus.
    void refreshRequested();

protected:
    void drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    void drawBranches(QPainter* painter, const QRect& rect, const QModelIndex& index) const override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool event(QEvent* event) override;

private:
    /// The row under `position` when the position is on the row itself and not on its expand arrow.
    [[nodiscard]] QModelIndex rowAt(const QPoint& position) const;

    QPersistentModelIndex m_hover;
    QPersistentModelIndex m_pressed;
    const FolderInfoCache* m_cache = nullptr;
};

class FolderDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    FolderDelegate(QFileSystemModel* model, FolderInfoCache* cache, QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option,
                   const QModelIndex& index) override;

private:
    QFileSystemModel* m_model;
    FolderInfoCache* m_cache;
};

} // namespace rl::explorer
