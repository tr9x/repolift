/*
 * RepoLift — navigation rail implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/widgets/NavigationRail.hpp"

#include "core/AppInfo.hpp"
#include "core/IconProvider.hpp"
#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QEvent>
#include <QFontMetrics>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

namespace rl {

namespace {
constexpr int kWideWidth = 226;
constexpr int kCompactWidth = 72;
} // namespace

NavButton::NavButton(const QString& iconName, QWidget* parent)
    : QAbstractButton(parent)
    , m_iconName(iconName)
{
    setCheckable(true);
    setAutoExclusive(true);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize NavButton::sizeHint() const
{
    return m_compact ? QSize(72, 46) : QSize(200, 46);
}

QSize NavButton::minimumSizeHint() const
{
    return m_compact ? QSize(72, 46) : QSize(120, 46);
}

void NavButton::setCompact(bool compact)
{
    if (m_compact == compact) {
        return;
    }
    m_compact = compact;
    updateGeometry();
    update();
}

void NavButton::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette& pal = palette();
    const QColor accent = theme::accent(pal);
    const QRectF area = QRectF(rect()).adjusted(10, 2, -10, -2);

    QColor fill = Qt::transparent;
    if (isChecked()) {
        fill = theme::withAlpha(accent, 42);
    } else if (isDown()) {
        fill = theme::withAlpha(theme::text(pal), 40);
    } else if (underMouse()) {
        fill = theme::withAlpha(theme::text(pal), 22);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawRoundedRect(area, 10, 10);

    if (isChecked()) {
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(area.left(), area.top() + 10, 3.5, area.height() - 20), 1.75, 1.75);
    }
    if (hasFocus() && !isChecked()) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(accent, 1.5));
        painter.drawRoundedRect(area, 10, 10);
    }

    const int iconSize = 22;
    const QIcon icon = icons::get(m_iconName);
    const QPixmap pixmap = icon.pixmap(QSize(iconSize, iconSize), devicePixelRatioF(),
                                       isEnabled() ? QIcon::Normal : QIcon::Disabled);
    const qreal iconLeft = m_compact ? area.center().x() - iconSize / 2.0 : area.left() + 16;
    const QRectF iconRect(iconLeft, area.center().y() - iconSize / 2.0, iconSize, iconSize);
    painter.drawPixmap(iconRect.topLeft(), pixmap);
    if (m_compact) {
        return;
    }

    QFont labelFont = font();
    labelFont.setBold(isChecked());
    painter.setFont(labelFont);
    painter.setPen(isChecked() ? accent : theme::text(pal));
    const QRectF textRect(iconRect.right() + 12, area.top(), area.right() - iconRect.right() - 20, area.height());
    painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                     QFontMetrics(labelFont).elidedText(text(), Qt::ElideRight, static_cast<int>(textRect.width())));
}

NavigationRail::NavigationRail(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("NavRail"));
    setFixedWidth(kWideWidth);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 18, 0, 14);
    layout->setSpacing(4);

    auto* brand = new QWidget(this);
    m_brandRow = brand;
    auto* brandLayout = new QHBoxLayout(brand);
    brandLayout->setContentsMargins(22, 0, 16, 14);
    brandLayout->setSpacing(10);
    m_brandIcon = new QLabel(brand);
    m_brandIcon->setPixmap(QIcon(QStringLiteral(":/icons/repolift.svg")).pixmap(QSize(30, 30)));
    m_brandName = ui::makeLabel(QString(app::kDisplayName), "heading", brand);
    brandLayout->addWidget(m_brandIcon);
    brandLayout->addWidget(m_brandName, 1);
    layout->addWidget(brand);

    m_group = new QButtonGroup(this);
    m_group->setExclusive(true);
    const struct {
        Page page;
        const char* icon;
    } entries[] = {
        {Page::NewProject, "folder-new"},
        {Page::LocalProject, "vcs-commit"},
        {Page::Repositories, "folder-remote"},
        {Page::Settings, "configure"},
    };
    for (const auto& entry : entries) {
        auto* button = new NavButton(QString::fromLatin1(entry.icon), this);
        m_group->addButton(button, static_cast<int>(entry.page));
        m_buttons.append(button);
        layout->addWidget(button);
    }
    connect(m_group, &QButtonGroup::idClicked, this,
            [this](int id) { emit pageRequested(static_cast<Page>(id)); });

    layout->addStretch(1);
    m_footer = new QLabel(this);
    m_footer->setTextFormat(Qt::RichText);
    m_footer->setContentsMargins(22, 0, 12, 0);
    m_footer->setProperty("role", QStringLiteral("hint"));
    layout->addWidget(m_footer);

    m_buttons.first()->setChecked(true);
    retranslateUi();
}

void NavigationRail::setCurrent(Page page)
{
    if (QAbstractButton* button = m_group->button(static_cast<int>(page))) {
        button->setChecked(true);
    }
}

void NavigationRail::setCompact(bool compact)
{
    if (m_compact == compact) {
        return;
    }
    m_compact = compact;
    applyCompact();
}

void NavigationRail::applyCompact()
{
    setFixedWidth(m_compact ? kCompactWidth : kWideWidth);
    m_brandName->setVisible(!m_compact);
    m_footer->setVisible(!m_compact);
    auto* brandLayout = qobject_cast<QHBoxLayout*>(m_brandRow->layout());
    if (brandLayout != nullptr) {
        brandLayout->setContentsMargins(m_compact ? 0 : 22, 0, m_compact ? 0 : 16, 14);
        brandLayout->setAlignment(m_brandIcon, m_compact ? Qt::AlignHCenter : Qt::Alignment());
    }
    for (NavButton* button : std::as_const(m_buttons)) {
        button->setCompact(m_compact);
    }
    retranslateUi();   // tool tips differ between the modes
}

void NavigationRail::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QFrame::changeEvent(event);
}

void NavigationRail::retranslateUi()
{
    struct Text {
        QString label;
        QString tip;
    };
    const Text texts[] = {
        {tr("New project"), tr("Upload a local folder as a new GitHub repository (Ctrl+1)")},
        {tr("Local project"), tr("Review changes, commit and push an existing project (Ctrl+2)")},
        {tr("My repositories"), tr("Browse, clone and manage your GitHub repositories (Ctrl+3)")},
        {tr("Keys and Settings"), tr("SSH keys, GitHub token, git identity, language and about (Ctrl+4)")},
    };
    for (int i = 0; i < m_buttons.size() && i < 4; ++i) {
        m_buttons[i]->setText(texts[i].label);
        m_buttons[i]->setToolTip(m_compact ? QStringLiteral("%1 — %2").arg(texts[i].label, texts[i].tip) : texts[i].tip);
        m_buttons[i]->update();
    }
    m_footer->setText(tr("v%1 · by %2").arg(app::version(), QString(app::kAuthorHandleHtml)));
}

} // namespace rl
