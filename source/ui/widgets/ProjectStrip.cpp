/*
 * RepoLift — project strip implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/widgets/ProjectStrip.hpp"

#include "core/IconProvider.hpp"
#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/widgets/ElidedLabel.hpp"
#include "ui/widgets/FlowLayout.hpp"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QPainter>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace rl {

/// The big rounded tile with the folder icon.
class ProjectStrip::Tile : public QWidget {
public:
    explicit Tile(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(58, 58);
    }

    void setMuted(bool muted)
    {
        if (m_muted != muted) {
            m_muted = muted;
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QPalette& pal = QGuiApplication::palette();
        const QColor tone = m_muted ? theme::subtleText(pal) : theme::accent(pal);
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme::withAlpha(tone, m_muted ? 30 : 40));
        painter.drawRoundedRect(QRectF(rect()), 16, 16);
        const qreal ratio = painter.device()->devicePixelRatioF();
        painter.drawPixmap(QPointF((width() - 30) / 2.0, (height() - 30) / 2.0),
                           icons::tinted(m_muted ? QStringLiteral("folder-new") : QStringLiteral("folder-open"), 30, ratio,
                                         tone));
    }

private:
    bool m_muted = false;
};

namespace {

/// "~/Projects/app" instead of "/home/me/Projects/app".
QString shortPath(const QString& path)
{
    const QString home = QDir::cleanPath(QDir::homePath());
    if (path == home) {
        return QStringLiteral("~");
    }
    return path.startsWith(home + QLatin1Char('/')) ? QStringLiteral("~") + path.mid(home.size()) : path;
}

} // namespace

ProjectStrip::ProjectStrip(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("ProjectStrip"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(16);

    m_tile = new Tile(this);
    row->addWidget(m_tile, 0, Qt::AlignVCenter);

    auto* column = new QVBoxLayout();
    column->setSpacing(3);
    m_name = new ElidedLabel(this);
    QFont nameFont = m_name->font();
    nameFont.setPointSizeF(nameFont.pointSizeF() * 1.45);
    nameFont.setWeight(QFont::Bold);
    m_name->setFont(nameFont);
    m_path = new ElidedLabel(this);
    m_path->setProperty("role", QStringLiteral("hint"));
    m_chips = new FlowLayout(6, 6);   // wraps into a second row instead of making the page wider
    m_chips->setContentsMargins(0, 4, 0, 0);
    column->addWidget(m_name);
    column->addWidget(m_path);
    column->addLayout(m_chips);
    row->addLayout(column, 1);

    m_button = new QPushButton(this);
    row->addWidget(m_button, 0, Qt::AlignTop);
    connect(m_button, &QPushButton::clicked, this, &ProjectStrip::onButtonClicked);

    retranslateUi();
    applyState();
}

void ProjectStrip::setFolder(const QString& folder)
{
    m_folder = QDir::cleanPath(folder);
    applyState();
}

void ProjectStrip::clearFolder()
{
    m_folder.clear();
    clearChips();
    applyState();
}

void ProjectStrip::setEmptyText(const QString& title, const QString& hint)
{
    m_emptyTitle = title;
    m_emptyHint = hint;
    if (m_folder.isEmpty()) {
        applyState();
    }
}

void ProjectStrip::setDragActive(bool active)
{
    if (m_dragActive != active) {
        m_dragActive = active;
        update();
    }
}

void ProjectStrip::clearChips()
{
    while (QLayoutItem* item = m_chips->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

void ProjectStrip::setChips(const QList<Chip>& chips)
{
    clearChips();
    for (const Chip& chip : chips) {
        QLabel* badge = ui::makeBadge(chip.text, chip.kind, this);
        badge->setToolTip(chip.toolTip);
        m_chips->addWidget(badge);
    }
}

QStringList ProjectStrip::chipTexts() const
{
    QStringList texts;
    for (int i = 0; i < m_chips->count(); ++i) {
        if (const auto* badge = qobject_cast<const QLabel*>(m_chips->itemAt(i)->widget())) {
            texts.append(badge->text());
        }
    }
    return texts;
}

QString ProjectStrip::nameText() const
{
    return m_name->text();
}

QString ProjectStrip::pathText() const
{
    return m_path->text();
}

void ProjectStrip::applyState()
{
    const bool empty = m_folder.isEmpty();
    m_tile->setMuted(empty);
    layout()->setContentsMargins(empty ? QMargins(18, 14, 18, 14) : QMargins());
    if (empty) {
        m_name->setText(m_emptyTitle);
        m_path->setText(m_emptyHint);
        m_path->setToolTip(QString());
        m_button->setText(tr("Choose folder…"));
        m_button->setIcon(icons::get(QStringLiteral("document-open")));
        m_button->setToolTip(tr("Open a window to choose the project folder (Ctrl+O)"));
    } else {
        const QString name = QFileInfo(m_folder).fileName();
        m_name->setText(name.isEmpty() ? m_folder : name);
        m_path->setText(shortPath(m_folder));
        m_path->setToolTip(QDir::toNativeSeparators(m_folder));
        m_button->setText(tr("Show in file manager"));
        m_button->setIcon(icons::get(QStringLiteral("folder-open")));
        m_button->setToolTip(tr("Open this folder in your file manager"));
    }
    update();
}

void ProjectStrip::onButtonClicked()
{
    if (m_folder.isEmpty()) {
        emit chooseFolderRequested();
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(m_folder))) {
        emit revealFailed();
    }
}

void ProjectStrip::retranslateUi()
{
    applyState();
}

void ProjectStrip::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::ApplicationPaletteChange) {
        update();
    }
    QFrame::changeEvent(event);
}

void ProjectStrip::paintEvent(QPaintEvent* event)
{
    QFrame::paintEvent(event);
    if (!m_folder.isEmpty()) {
        return;   // a project is shown flat on its card
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor accent = theme::accent(QGuiApplication::palette());
    QPen pen(theme::withAlpha(accent, m_dragActive ? 255 : 150), 1.5, Qt::CustomDashLine);
    pen.setDashPattern({4.0, 3.5});
    painter.setPen(pen);
    painter.setBrush(theme::withAlpha(accent, m_dragActive ? 40 : 10));
    painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 14, 14);
}

} // namespace rl
