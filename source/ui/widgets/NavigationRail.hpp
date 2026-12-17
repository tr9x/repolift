/*
 * RepoLift — left navigation rail with four page buttons.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include "core/Notifier.hpp"

#include <QAbstractButton>
#include <QFrame>
#include <QList>
#include <QString>

class QButtonGroup;
class QLabel;

namespace rl {

/// Flat navigation entry: icon + text, accent bar and tint when selected. Colours come from the palette.
class NavButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit NavButton(const QString& iconName, QWidget* parent = nullptr);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

    /// Compact mode: only the icon, centred; the text moves into the tool tip (see NavigationRail).
    void setCompact(bool compact);
    [[nodiscard]] bool isCompact() const { return m_compact; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_iconName;
    bool m_compact = false;
};

class NavigationRail : public QFrame {
    Q_OBJECT
public:
    explicit NavigationRail(QWidget* parent = nullptr);

    void setCurrent(Page page);

    /// Narrow rail (72 px) with icons only. The labels stay available as tool tips.
    void setCompact(bool compact);
    [[nodiscard]] bool isCompact() const { return m_compact; }

signals:
    void pageRequested(rl::Page page);

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();
    void applyCompact();

    QButtonGroup* m_group = nullptr;
    QList<NavButton*> m_buttons;
    QLabel* m_brandIcon = nullptr;
    QLabel* m_brandName = nullptr;
    QLabel* m_footer = nullptr;
    QWidget* m_brandRow = nullptr;
    bool m_compact = false;
};

} // namespace rl
