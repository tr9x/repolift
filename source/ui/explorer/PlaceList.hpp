/*
 * RepoLift — the "Places" list of the Explorer: home folder, the projects folder, disks and folders added by the user.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QList>
#include <QListWidget>
#include <QString>

namespace rl::explorer {

struct Place {
    QString name;
    QString iconName;
    QString path;
    bool starred = false;   ///< the projects folder: the place the Explorer starts in
    bool custom = false;    ///< added by the user (and removable)

    [[nodiscard]] bool operator==(const Place&) const = default;
};

class PlaceList : public QListWidget {
    Q_OBJECT
public:
    explicit PlaceList(QWidget* parent = nullptr);

    void setPlaces(const QList<Place>& places);
    [[nodiscard]] QList<Place> places() const;
    /// Marks the place whose folder is `path` (nothing is marked when there is no such place).
    void setCurrentPath(const QString& path);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override { return sizeHint(); }

signals:
    void placeActivated(const QString& path);
    void placeMenuRequested(const QString& path, const QPoint& globalPosition);

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    enum DataRole { PathRole = Qt::UserRole, IconRole, StarredRole, CustomRole };
};

} // namespace rl::explorer
