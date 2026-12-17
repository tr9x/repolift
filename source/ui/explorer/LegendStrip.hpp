/*
 * RepoLift — a short key to the emblems of the folder tree ("changes · to send · up to date · local only · no Git").
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QWidget>

namespace rl::explorer {

class LegendStrip : public QWidget {
    Q_OBJECT
public:
    explicit LegendStrip(QWidget* parent = nullptr);

    [[nodiscard]] QSize sizeHint() const override { return {260, 46}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {200, 46}; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
};

} // namespace rl::explorer
