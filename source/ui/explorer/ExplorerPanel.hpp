/*
 * RepoLift — the Explorer: a read-only panel next to the pages that lets the user pick a project folder in the program
 * itself (places, path, folder tree with the git state of every project).
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include "core/FolderProbe.hpp"
#include "ui/explorer/PlaceList.hpp"

#include <QElapsedTimer>
#include <QFrame>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class QFileSystemModel;
class QLabel;
class QLineEdit;
class QModelIndex;
class QStackedWidget;
class QToolButton;

namespace rl {
class Settings;
}

namespace rl::explorer {

class BreadcrumbBar;
class FolderTreeView;

class ExplorerPanel : public QFrame {
    Q_OBJECT
public:
    explicit ExplorerPanel(Settings* settings, QWidget* parent = nullptr);

    /// The folder whose subfolders the tree shows.
    [[nodiscard]] QString location() const { return m_location; }
    /// The folder marked with a star in the places (where projects live); empty when there is none.
    [[nodiscard]] QString projectsFolder() const { return m_projectsFolder; }
    [[nodiscard]] QList<Place> places() const;
    [[nodiscard]] FolderInfoCache* cache() { return &m_cache; }

    [[nodiscard]] bool canGoBack() const { return m_historyIndex > 0; }
    [[nodiscard]] bool canGoForward() const { return m_historyIndex + 1 < m_history.size(); }
    [[nodiscard]] bool canGoUp() const;

    /// Shows the subfolders of `folder`. Returns false (and changes nothing) when it is not a folder.
    /// `remember` adds the folder to the history that Back / Forward walk through.
    bool setLocation(const QString& folder, bool remember = true);
    void goBack();
    void goForward();
    void goUp();

    /// Makes `folder` visible and selected (used when a project was opened by other means than a click here).
    void revealFolder(const QString& folder);
    /// `folder` changed (a commit, a push ...): looks at its git state again.
    void refreshFolder(const QString& folder);
    /// While an operation runs, no other project can be opened from here (browsing stays possible).
    void setBusy(bool busy);
    /// The window became active again: what changed on the disk in the meantime is looked at again.
    void onWindowActivated();
    /// F6: replaces the clickable path with a text box.
    void editPath();
    void focusTree();

signals:
    /// The user chose `path` as the project to work with.
    void folderActivated(const QString& path);
    void collapseRequested();
    void statusMessage(const QString& text, int timeoutMs);

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildUi();
    void applyStyle();
    void retranslateUi();

    void rebuildPlaces();
    void refreshVolumes();
    [[nodiscard]] QList<Place> buildPlaces() const;
    [[nodiscard]] QString detectProjectsFolder() const;

    void activate(const QString& path);
    void onRowClicked(const QModelIndex& index);
    void showFolderMenu(const QPoint& viewportPosition);
    void showPlaceMenu(const QString& path, const QPoint& globalPosition);
    void addPlace();
    void setProjectsFolder(const QString& path);
    void removePlace(const QString& path);
    void copyPath(const QString& path);
    void showInFileManager(const QString& path);
    void refreshAll();
    void refreshSelected();
    [[nodiscard]] QString selectedPath() const;

    void endPathEdit(bool returnFocusToTree);
    void commitPathEdit();
    void updateNavigationButtons();
    void updateEmptyState();
    void tryReveal();
    void ensureCompleter();

    Settings* m_settings;
    FolderInfoCache m_cache{this};
    QFileSystemModel* m_model = nullptr;
    FolderTreeView* m_tree = nullptr;
    PlaceList* m_places = nullptr;
    BreadcrumbBar* m_breadcrumb = nullptr;
    QLineEdit* m_pathEdit = nullptr;
    QStackedWidget* m_pathStack = nullptr;
    QStackedWidget* m_treeStack = nullptr;
    QLabel* m_emptyHint = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_placesHeading = nullptr;
    QLabel* m_foldersHeading = nullptr;
    QToolButton* m_refresh = nullptr;
    QToolButton* m_collapse = nullptr;
    QToolButton* m_addPlace = nullptr;
    QToolButton* m_back = nullptr;
    QToolButton* m_forward = nullptr;
    QToolButton* m_up = nullptr;

    QString m_location;
    QString m_projectsFolder;
    QString m_pendingReveal;
    QString m_appliedStyle;
    QString m_lastActivated;
    QElapsedTimer m_lastActivatedClock;
    QStringList m_history;
    QList<Place> m_volumes;
    bool m_volumesRunning = false;
    qsizetype m_historyIndex = -1;
    bool m_busy = false;
    bool m_locationLoaded = false;
    bool m_locationReadable = true;   ///< asked once per folder, not on every row that arrives
    mutable QHash<QString, bool> m_dirCache;   ///< folder exists? - answers of the file system, kept until the window is activated
    [[nodiscard]] bool dirExists(const QString& path) const;
    bool m_completerReady = false;
};

} // namespace rl::explorer
