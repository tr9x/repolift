/*
 * RepoLift — the current location as clickable segments ("~ › Projects › Apps").
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QList>
#include <QRectF>
#include <QString>
#include <QWidget>

namespace rl::explorer {

class BreadcrumbBar : public QWidget {
    Q_OBJECT
public:
    explicit BreadcrumbBar(QWidget* parent = nullptr);

    /// `homePath` is shown as "~"; a location outside of it starts at "/".
    void setPath(const QString& path, const QString& homePath);

    /// Paths of the segments, from the first one to the current folder (for the tests).
    [[nodiscard]] QStringList segmentPaths() const;
    [[nodiscard]] QStringList segmentTexts() const;

    [[nodiscard]] QSize sizeHint() const override { return {220, 32}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {90, 32}; }

signals:
    void segmentClicked(const QString& path);
    /// The empty space to the right of the last segment was clicked: the panel offers to type a path.
    void editRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct Segment {
        QString text;
        QString path;
        QRectF rect;
        bool visible = false;
    };

    static constexpr int kMoreButton = -2;   ///< the "…" that stands for the segments that did not fit

    void layoutSegments();
    [[nodiscard]] int firstVisible() const;
    [[nodiscard]] int segmentAt(const QPointF& position) const;

    QList<Segment> m_segments;
    int m_hover = -1;
};

} // namespace rl::explorer
