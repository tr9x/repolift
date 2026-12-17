/*
 * RepoLift — round avatar (GitHub profile picture) with a placeholder circle.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QPixmap>
#include <QString>
#include <QWidget>

namespace rl {

class AvatarLabel : public QWidget {
    Q_OBJECT
public:
    explicit AvatarLabel(int diameter = 32, QWidget* parent = nullptr);

    void setAvatar(const QPixmap& pixmap);
    /// Placeholder shown while no picture is available (first letter of the login).
    void setPlaceholder(const QString& text);
    void clear();

    [[nodiscard]] QSize sizeHint() const override { return {m_diameter, m_diameter}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int m_diameter;
    QPixmap m_pixmap;
    QString m_placeholder;
};

} // namespace rl
