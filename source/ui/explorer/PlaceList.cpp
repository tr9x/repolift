/*
 * RepoLift — place list implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/explorer/PlaceList.hpp"

#include "core/IconProvider.hpp"
#include "core/Theme.hpp"
#include "ui/explorer/ExplorerStyle.hpp"

#include <QDir>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QStyledItemDelegate>

namespace rl::explorer {

namespace {

class PlaceDelegate : public QStyledItemDelegate {
public:
    PlaceDelegate(int iconRole, int starredRole, QObject* parent)
        : QStyledItemDelegate(parent)
        , m_iconRole(iconRole)
        , m_starredRole(starredRole)
    {
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const QPalette& pal = QGuiApplication::palette();
        const bool enabled = option.state & QStyle::State_Enabled;
        const bool selected = option.state & QStyle::State_Selected;
        const bool hover = enabled && (option.state & QStyle::State_MouseOver);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setRenderHint(QPainter::TextAntialiasing);
        const QRectF row = QRectF(option.rect).adjusted(2, 1, -2, -1);
        paintRowBackground(painter, row, selected, hover, pal);

        const qreal ratio = painter->device()->devicePixelRatioF();
        const QColor iconColor = selected ? theme::accent(pal) : theme::subtleText(pal);
        painter->drawPixmap(QPointF(row.left() + 12, row.center().y() - 9),
                            icons::tinted(index.data(m_iconRole).toString(), 18, ratio, iconColor));

        QFont font = option.font;
        font.setWeight(selected ? QFont::DemiBold : QFont::Normal);
        painter->setFont(font);
        painter->setPen(enabled ? theme::text(pal) : theme::subtleText(pal));
        const bool starred = index.data(m_starredRole).toBool();
        const int textWidth = static_cast<int>(row.width()) - 42 - (starred ? 34 : 12);
        painter->drawText(QRectF(row.left() + 42, row.top(), textWidth, row.height()), Qt::AlignVCenter | Qt::AlignLeft,
                          QFontMetrics(font).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textWidth));

        if (starred) {
            painter->drawPixmap(QPointF(row.right() - 26, row.center().y() - 7),
                                icons::tinted(QStringLiteral("starred"), 14, ratio, theme::accent(pal)));
        }
        painter->restore();
    }

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        return {0, kPlaceRowHeight};
    }

private:
    int m_iconRole;
    int m_starredRole;
};

} // namespace

PlaceList::PlaceList(QWidget* parent)
    : QListWidget(parent)
{
    setObjectName(QStringLiteral("PlaceList"));
    setFrameShape(QFrame::NoFrame);
    setMouseTracking(true);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setItemDelegate(new PlaceDelegate(IconRole, StarredRole, this));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setContextMenuPolicy(Qt::CustomContextMenu);

    connect(this, &QListWidget::itemClicked, this,
            [this](const QListWidgetItem* item) { emit placeActivated(item->data(PathRole).toString()); });
    connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& position) {
        if (const QListWidgetItem* item = itemAt(position)) {
            emit placeMenuRequested(item->data(PathRole).toString(), viewport()->mapToGlobal(position));
        }
    });
}

void PlaceList::setPlaces(const QList<Place>& places)
{
    const QSignalBlocker blocker(this);
    clear();
    for (const Place& place : places) {
        auto* item = new QListWidgetItem(place.name, this);
        item->setData(PathRole, place.path);
        item->setData(IconRole, place.iconName);
        item->setData(StarredRole, place.starred);
        item->setData(CustomRole, place.custom);
        item->setToolTip(QDir::toNativeSeparators(place.path));
    }
    setFixedHeight(sizeHint().height());
}

QList<Place> PlaceList::places() const
{
    QList<Place> result;
    for (int row = 0; row < count(); ++row) {
        const QListWidgetItem* entry = item(row);
        result.append({entry->text(), entry->data(IconRole).toString(), entry->data(PathRole).toString(),
                       entry->data(StarredRole).toBool(), entry->data(CustomRole).toBool()});
    }
    return result;
}

void PlaceList::setCurrentPath(const QString& path)
{
    const QSignalBlocker blocker(this);
    for (int row = 0; row < count(); ++row) {
        if (item(row)->data(PathRole).toString() == path) {
            setCurrentRow(row);
            return;
        }
    }
    clearSelection();
    setCurrentRow(-1);
}

QSize PlaceList::sizeHint() const
{
    return {260, static_cast<int>(count()) * kPlaceRowHeight + 2};
}

void PlaceList::keyPressEvent(QKeyEvent* event)
{
    // The style may turn a single click into "activated"; Enter is handled here so that only the keyboard uses it.
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space)
        && currentItem() != nullptr) {
        emit placeActivated(currentItem()->data(PathRole).toString());
        event->accept();
        return;
    }
    QListWidget::keyPressEvent(event);
}

} // namespace rl::explorer
