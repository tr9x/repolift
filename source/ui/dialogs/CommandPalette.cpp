/*
 * RepoLift — the command palette (Ctrl+K).
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/dialogs/CommandPalette.hpp"

#include "core/FuzzyMatch.hpp"
#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"

#include <QEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QScreen>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

namespace rl {

namespace {

constexpr int kPaletteWidth = 560;
constexpr int kMaxShown = 40;
constexpr int kRowHeight = 50;

constexpr int kEntryRole = Qt::UserRole;
constexpr int kDetailRole = Qt::UserRole + 1;
constexpr int kGroupRole = Qt::UserRole + 2;

/// Two lines per entry: the title, and under it (quieter) where it leads; the group is written at the right edge.
class EntryDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        painter->save();
        const QPalette& palette = option.palette;
        const bool selected = option.state & QStyle::State_Selected;
        const QRectF row = QRectF(option.rect).adjusted(4, 2, -4, -2);
        if (selected) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(theme::withAlpha(theme::accent(palette), 56));
            painter->drawRoundedRect(row, 8, 8);
        }
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        const QRectF iconRect(row.left() + 10, row.center().y() - 11, 22, 22);
        icon.paint(painter, iconRect.toRect());

        const QFontMetrics metrics(option.font);
        QFont small = option.font;
        if (option.font.pointSizeF() > 0) {
            small.setPointSizeF(option.font.pointSizeF() * 0.88);
        }
        const QFontMetrics smallMetrics(small);
        const QString group = index.data(kGroupRole).toString();
        const qreal groupWidth = group.isEmpty() ? 0 : smallMetrics.horizontalAdvance(group) + 8;
        const qreal left = iconRect.right() + 12;
        const qreal right = row.right() - 12 - groupWidth;
        const QString detail = index.data(kDetailRole).toString();

        painter->setPen(theme::text(palette));
        const QRectF titleRect(left, row.top() + (detail.isEmpty() ? 0 : 5), right - left, metrics.height() + 2);
        QFont bold = option.font;
        bold.setWeight(QFont::DemiBold);
        painter->setFont(bold);
        painter->drawText(detail.isEmpty() ? QRectF(left, row.top(), right - left, row.height()) : titleRect,
                          Qt::AlignVCenter | Qt::AlignLeft,
                          QFontMetrics(bold).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                                        int(right - left)));
        if (!detail.isEmpty()) {
            painter->setFont(small);
            painter->setPen(theme::subtleText(palette));
            painter->drawText(QRectF(left, titleRect.bottom() + 1, right - left, smallMetrics.height() + 2),
                              Qt::AlignVCenter | Qt::AlignLeft,
                              smallMetrics.elidedText(detail, Qt::ElideMiddle, int(right - left)));
        }
        if (!group.isEmpty()) {
            painter->setFont(small);
            painter->setPen(theme::subtleText(palette));
            painter->drawText(QRectF(row.right() - 10 - groupWidth, row.top(), groupWidth, row.height()),
                              Qt::AlignVCenter | Qt::AlignRight, group);
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {0, kRowHeight}; }
};

} // namespace

CommandPalette::CommandPalette(QWidget* parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setObjectName(QStringLiteral("CommandPalette"));
    setAttribute(Qt::WA_DeleteOnClose, false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 10);
    layout->setSpacing(8);

    m_search = new QLineEdit(this);
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    layout->addWidget(m_search);

    m_list = new QListWidget(this);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setUniformItemSizes(true);
    m_list->setIconSize(QSize(22, 22));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setMinimumHeight(kRowHeight * 8);
    m_list->setItemDelegate(new EntryDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setFocusPolicy(Qt::NoFocus);   // the search box keeps the focus; arrow keys are forwarded
    layout->addWidget(m_list, 1);

    m_empty = ui::makeLabel({}, "hint", this);
    m_empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_empty);

    m_hint = ui::makeLabel({}, "hint", this);
    layout->addWidget(m_hint);

    connect(m_search, &QLineEdit::textChanged, this, &CommandPalette::refill);
    connect(m_list, &QListWidget::itemClicked, this, [this] { activateCurrent(); });
    setFixedWidth(kPaletteWidth);
    retranslateUi();
}

void CommandPalette::setEntries(QList<PaletteEntry> entries)
{
    m_entries = std::move(entries);
    m_search->clear();
    refill();
}

void CommandPalette::setQuery(const QString& text)
{
    m_search->setText(text);
}

int CommandPalette::visibleCount() const
{
    return m_list->count();
}

QString CommandPalette::currentTitle() const
{
    const QListWidgetItem* item = m_list->currentItem();
    return item != nullptr ? item->data(Qt::DisplayRole).toString() : QString();
}

void CommandPalette::refill()
{
    const QString query = m_search->text();
    struct Hit {
        int index;
        int points;
    };
    QList<Hit> hits;
    for (int i = 0; i < m_entries.size(); ++i) {
        const PaletteEntry& entry = m_entries.at(i);
        const auto title = fuzzy::score(query, entry.title);
        const auto detail = fuzzy::score(query, entry.detail + QLatin1Char(' ') + entry.keywords);
        if (!title && !detail) {
            continue;
        }
        // a match in the title counts double; with no query the order of the entries is kept
        hits.append({i, query.simplified().isEmpty() ? 0 : qMax(title.value_or(-1) * 2, detail.value_or(-1))});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.points > b.points; });

    m_list->setUpdatesEnabled(false);
    m_list->clear();
    for (const Hit& hit : std::as_const(hits)) {
        if (m_list->count() >= kMaxShown) {
            break;
        }
        const PaletteEntry& entry = m_entries.at(hit.index);
        auto* item = new QListWidgetItem(entry.icon, entry.title, m_list);
        item->setData(kEntryRole, hit.index);
        item->setData(kDetailRole, entry.detail);
        item->setData(kGroupRole, entry.group);
        item->setToolTip(entry.detail);
    }
    if (m_list->count() > 0) {
        m_list->setCurrentRow(0);
    }
    m_list->setUpdatesEnabled(true);
    m_empty->setVisible(m_list->count() == 0);
    m_list->setVisible(m_list->count() > 0);
    adjustSize();
}

void CommandPalette::activateCurrent()
{
    const QListWidgetItem* item = m_list->currentItem();
    if (item == nullptr) {
        return;
    }
    const int index = item->data(kEntryRole).toInt();
    if (index < 0 || index >= m_entries.size()) {
        return;
    }
    const std::function<void()> action = m_entries.at(index).run;
    hide();                // first close: the action may open a dialog or switch the page
    if (action) {
        action();
    }
}

void CommandPalette::popup()
{
    const QWidget* anchor = parentWidget() != nullptr ? parentWidget()->window() : nullptr;
    const QRect area = anchor != nullptr ? anchor->geometry() : (screen() != nullptr ? screen()->availableGeometry() : QRect());
    adjustSize();
    move(area.center().x() - width() / 2, area.top() + qMax(40, area.height() / 8));
    show();
    m_search->setFocus();
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        const int rows = m_list->count();
        switch (key->key()) {
        case Qt::Key_Down:
        case Qt::Key_Up:
            if (rows > 0) {
                const int step = key->key() == Qt::Key_Down ? 1 : -1;
                m_list->setCurrentRow((m_list->currentRow() + step + rows) % rows);
            }
            return true;
        case Qt::Key_Home:
        case Qt::Key_End:
            if (rows > 0 && (key->modifiers() & Qt::ControlModifier)) {
                m_list->setCurrentRow(key->key() == Qt::Key_Home ? 0 : rows - 1);
                return true;
            }
            break;
        case Qt::Key_PageDown:
        case Qt::Key_PageUp:
            if (rows > 0) {
                const int step = key->key() == Qt::Key_PageDown ? 6 : -6;
                m_list->setCurrentRow(qBound(0, m_list->currentRow() + step, rows - 1));
            }
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            activateCurrent();
            return true;
        case Qt::Key_Escape:
            hide();
            return true;
        default:
            break;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void CommandPalette::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
}

void CommandPalette::retranslateUi()
{
    m_search->setPlaceholderText(tr("Type to search pages, actions and recent projects…"));
    m_empty->setText(tr("Nothing found."));
    m_hint->setText(tr("↑ ↓ choose · Enter open · Esc close"));
}

} // namespace rl
