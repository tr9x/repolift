/*
 * RepoLift — Explorer panel implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "ui/explorer/ExplorerPanel.hpp"

#include "core/Async.hpp"
#include "core/IconProvider.hpp"
#include "core/Settings.hpp"
#include "core/Theme.hpp"
#include "ui/UiHelpers.hpp"
#include "ui/explorer/BreadcrumbBar.hpp"
#include "ui/explorer/FolderTree.hpp"
#include "ui/explorer/LegendStrip.hpp"

#include <QAction>
#include <QClipboard>
#include <QCompleter>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QProcess>
#include <QRegularExpression>
#include <QStyle>
#include <QStyleHints>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <chrono>
#include <utility>

namespace rl::explorer {

namespace {

constexpr int kStatusMs = 4000;

/// Folders in which people keep their projects; the first one that exists becomes the starred place.
constexpr std::array<QLatin1String, 10> kProjectFolderNames{
    QLatin1String("Projekty"), QLatin1String("Projects"), QLatin1String("projects"), QLatin1String("Dev"),
    QLatin1String("dev"),      QLatin1String("Code"),     QLatin1String("code"),     QLatin1String("src"),
    QLatin1String("git"),      QLatin1String("repos"),
};

QToolButton* makeTool(QWidget* parent, const QString& iconName, int iconSize = 16)
{
    auto* button = new QToolButton(parent);
    button->setIcon(icons::get(iconName));
    button->setIconSize(QSize(iconSize, iconSize));
    button->setAutoRaise(true);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QLabel* makeSection(QWidget* parent)
{
    auto* label = new QLabel(parent);
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * 0.80);
    font.setWeight(QFont::DemiBold);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 0.9);
    label->setFont(font);
    label->setProperty("role", QStringLiteral("hint"));
    return label;
}

/// Disks and USB sticks that the desktop mounted for the user. Reads the kernel's mount table as plain text and never
/// asks a file system anything (no statfs), so a stale network mount cannot make it hang. Still meant for a worker.
QList<Place> discoverVolumes()
{
    QList<Place> volumes;
    QFile table(QStringLiteral("/proc/self/mountinfo"));
    if (!table.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return volumes;
    }
    static const QStringList kRemote = {QStringLiteral("nfs"),  QStringLiteral("nfs4"),       QStringLiteral("cifs"),
                                        QStringLiteral("smb3"), QStringLiteral("fuse.sshfs"), QStringLiteral("9p"),
                                        QStringLiteral("afs"),  QStringLiteral("ceph"),       QStringLiteral("davfs")};
    const auto unescape = [](QString text) {
        // the kernel writes space, tab, newline and backslash as \040 \011 \012 \134
        static const QRegularExpression octal(QStringLiteral("\\\\([0-7]{3})"));
        QString out;
        qsizetype last = 0;
        for (auto it = octal.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch match = it.next();
            out += QStringView(text).mid(last, match.capturedStart() - last);
            out += QChar(match.captured(1).toInt(nullptr, 8));
            last = match.capturedEnd();
        }
        out += QStringView(text).mid(last);
        return out;
    };
    while (!table.atEnd()) {
        const QString line = QString::fromUtf8(table.readLine());
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const qsizetype dash = parts.indexOf(QStringLiteral("-"));
        if (parts.size() < 7 || dash < 6 || dash + 1 >= parts.size()) {
            continue;
        }
        const QString root = QDir::cleanPath(unescape(parts.at(4)));
        const bool userVolume = root.startsWith(QLatin1String("/run/media/")) || root.startsWith(QLatin1String("/media/"))
                                || root.startsWith(QLatin1String("/mnt/"));
        if (!userVolume || kRemote.contains(parts.at(dash + 1))) {
            continue;
        }
        const Place place{QFileInfo(root).fileName(), QStringLiteral("drive-harddisk"), root, false, false};
        if (!volumes.contains(place)) {
            volumes.append(place);
        }
    }
    return volumes;
}

QString cleanAbsolute(const QString& path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

} // namespace

ExplorerPanel::ExplorerPanel(Settings* settings, QWidget* parent)
    : QFrame(parent)
    , m_settings(settings)
{
    setObjectName(QStringLiteral("ExplorerPanel"));
    setMinimumWidth(250);
    buildUi();
    retranslateUi();
    applyStyle();

    m_projectsFolder = detectProjectsFolder();
    rebuildPlaces();
    refreshVolumes();

    QString start = m_settings->get<QString>(keys::kExplorerLocation);
    if (start.isEmpty() || !QFileInfo(start).isDir()) {
        start = m_projectsFolder.isEmpty() ? QDir::homePath() : m_projectsFolder;
    }
    setLocation(start);
}

void ExplorerPanel::buildUi()
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // title row
    auto* titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(18, 12, 10, 2);
    titleRow->setSpacing(2);
    m_title = ui::makeLabel(QString(), "heading", this);
    m_refresh = makeTool(this, QStringLiteral("view-refresh"));
    m_collapse = makeTool(this, QStringLiteral("sidebar-collapse"));
    titleRow->addWidget(m_title, 1);
    titleRow->addWidget(m_refresh);
    titleRow->addWidget(m_collapse);
    layout->addLayout(titleRow);

    // places
    m_placesHeading = makeSection(this);
    m_addPlace = makeTool(this, QStringLiteral("list-add"), 14);
    m_addPlace->setFixedSize(22, 22);
    auto* placesHeadingRow = new QHBoxLayout();
    placesHeadingRow->setContentsMargins(18, 2, 12, 0);
    placesHeadingRow->addWidget(m_placesHeading, 1);
    placesHeadingRow->addWidget(m_addPlace);
    layout->addLayout(placesHeadingRow);
    m_places = new PlaceList(this);
    auto* placesRow = new QHBoxLayout();
    placesRow->setContentsMargins(8, 0, 8, 0);
    placesRow->addWidget(m_places);
    layout->addLayout(placesRow);

    // location: heading, navigation buttons and the path
    auto* location = new QFrame(this);
    location->setObjectName(QStringLiteral("ExplorerLocation"));
    auto* locationLayout = new QVBoxLayout(location);
    locationLayout->setContentsMargins(0, 4, 0, 0);
    locationLayout->setSpacing(0);
    m_foldersHeading = makeSection(location);
    auto* foldersHeadingRow = new QHBoxLayout();
    foldersHeadingRow->setContentsMargins(18, 6, 18, 4);
    foldersHeadingRow->addWidget(m_foldersHeading);
    locationLayout->addLayout(foldersHeadingRow);

    m_back = makeTool(location, QStringLiteral("go-previous"));
    m_forward = makeTool(location, QStringLiteral("go-next"));
    m_up = makeTool(location, QStringLiteral("go-up"));
    m_breadcrumb = new BreadcrumbBar(location);
    m_pathEdit = new QLineEdit(location);
    m_pathEdit->setObjectName(QStringLiteral("ExplorerPathEdit"));
    m_pathEdit->setClearButtonEnabled(true);
    m_pathEdit->installEventFilter(this);
    m_pathStack = new QStackedWidget(location);
    m_pathStack->addWidget(m_breadcrumb);
    m_pathStack->addWidget(m_pathEdit);
    m_pathStack->setCurrentWidget(m_breadcrumb);
    auto* navigationRow = new QHBoxLayout();
    navigationRow->setContentsMargins(12, 0, 12, 8);
    navigationRow->setSpacing(2);
    navigationRow->addWidget(m_back);
    navigationRow->addWidget(m_forward);
    navigationRow->addWidget(m_up);
    navigationRow->addSpacing(4);
    navigationRow->addWidget(m_pathStack, 1);
    locationLayout->addLayout(navigationRow);
    layout->addWidget(location);

    // the tree (or, when there is nothing to show, a short sentence in its place)
    m_model = new QFileSystemModel(this);
    m_model->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot);
    m_model->setReadOnly(true);
    m_model->setOption(QFileSystemModel::DontUseCustomDirectoryIcons);
    m_tree = new FolderTreeView(this);
    m_tree->setInfoCache(&m_cache);
    m_tree->setModel(m_model);
    for (int column = 1; column < m_model->columnCount(); ++column) {
        m_tree->hideColumn(column);
    }
    m_tree->setItemDelegate(new FolderDelegate(m_model, &m_cache, m_tree));
    m_emptyHint = ui::makeWrappedLabel(QString(), "hint", this);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->setMargin(18);
    m_treeStack = new QStackedWidget(this);
    m_treeStack->addWidget(m_tree);
    m_treeStack->addWidget(m_emptyHint);
    auto* treeRow = new QHBoxLayout();
    treeRow->setContentsMargins(6, 0, 6, 0);
    treeRow->addWidget(m_treeStack);
    layout->addLayout(treeRow, 1);

    // legend
    auto* legend = new QFrame(this);
    legend->setObjectName(QStringLiteral("ExplorerLegend"));
    auto* legendLayout = new QVBoxLayout(legend);
    legendLayout->setContentsMargins(0, 4, 0, 0);
    legendLayout->addWidget(new LegendStrip(legend));
    layout->addWidget(legend);

    // navigation
    connect(m_places, &PlaceList::placeActivated, this, [this](const QString& path) {
        if (!setLocation(path)) {
            emit statusMessage(tr("Folder not found: %1").arg(QDir::toNativeSeparators(path)), kStatusMs);
        }
    });
    connect(m_places, &PlaceList::placeMenuRequested, this, &ExplorerPanel::showPlaceMenu);
    connect(m_breadcrumb, &BreadcrumbBar::segmentClicked, this, [this](const QString& path) {
        if (!setLocation(path)) {
            emit statusMessage(tr("Folder not found: %1").arg(QDir::toNativeSeparators(path)), kStatusMs);
        }
    });
    connect(m_breadcrumb, &BreadcrumbBar::editRequested, this, &ExplorerPanel::editPath);
    connect(m_back, &QToolButton::clicked, this, &ExplorerPanel::goBack);
    connect(m_forward, &QToolButton::clicked, this, &ExplorerPanel::goForward);
    connect(m_up, &QToolButton::clicked, this, &ExplorerPanel::goUp);
    connect(m_collapse, &QToolButton::clicked, this, &ExplorerPanel::collapseRequested);
    connect(m_refresh, &QToolButton::clicked, this, &ExplorerPanel::refreshAll);
    connect(m_addPlace, &QToolButton::clicked, this, &ExplorerPanel::addPlace);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, &ExplorerPanel::commitPathEdit);
    connect(m_pathEdit, &QLineEdit::textEdited, this, [this] {
        if (m_pathEdit->property("invalid").toBool()) {
            m_pathEdit->setProperty("invalid", false);
            style()->unpolish(m_pathEdit);
            style()->polish(m_pathEdit);
        }
    });

    // the tree
    connect(m_tree, &FolderTreeView::rowClicked, this, &ExplorerPanel::onRowClicked);
    connect(m_tree, &FolderTreeView::rowDoubleClicked, this,
            [this](const QModelIndex& index) { activate(m_model->filePath(index)); });
    connect(m_tree, &FolderTreeView::rowChosen, this,
            [this](const QModelIndex& index) { activate(m_model->filePath(index)); });
    connect(m_tree, &FolderTreeView::refreshRequested, this, &ExplorerPanel::refreshSelected);
    connect(m_tree, &QWidget::customContextMenuRequested, this, &ExplorerPanel::showFolderMenu);
    connect(&m_cache, &FolderInfoCache::updated, m_tree, &FolderTreeView::relayout);
    connect(m_model, &QFileSystemModel::directoryLoaded, this, [this](const QString& path) {
        if (path == m_location) {
            m_locationLoaded = true;
            updateEmptyState();
        }
        tryReveal();
    });
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex& parent) {
        if (parent == m_tree->rootIndex()) {
            updateEmptyState();
        }
    });
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, [this](const QModelIndex& parent) {
        if (parent == m_tree->rootIndex()) {
            updateEmptyState();
        }
    });

    // keys that work while the focus is anywhere in the panel
    const auto addShortcut = [this](const QKeySequence& keys, auto action) {
        auto* shortcut = new QShortcut(keys, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, action);
    };
    addShortcut(QKeySequence(Qt::ALT | Qt::Key_Left), [this] { goBack(); });
    addShortcut(QKeySequence(Qt::ALT | Qt::Key_Right), [this] { goForward(); });
    addShortcut(QKeySequence(Qt::ALT | Qt::Key_Up), [this] { goUp(); });
    addShortcut(QKeySequence(Qt::Key_F6), [this] { editPath(); });
    addShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C), [this] { copyPath(selectedPath()); });
}

void ExplorerPanel::applyStyle()
{
    const QPalette& pal = QGuiApplication::palette();
    const QString sheet =
        QStringLiteral("QFrame#ExplorerPanel { background: %1; border: none; border-right: 1px solid %2; }"
                       "QFrame#ExplorerPanel QLabel { background: transparent; }"
                       "QFrame#ExplorerLocation, QFrame#ExplorerLegend { background: transparent; border: none; }"
                       "QFrame#ExplorerLegend { border-top: 1px solid %2; }"
                       "QTreeView#ExplorerTree, QListWidget#PlaceList { background: transparent; border: none; outline: 0; }"
                       "QTreeView#ExplorerTree::item, QListWidget#PlaceList::item { background: transparent; border: none; padding: 0; }"
                       "QTreeView#ExplorerTree::item:hover, QTreeView#ExplorerTree::item:selected,"
                       "QListWidget#PlaceList::item:hover, QListWidget#PlaceList::item:selected { background: transparent; }"
                       "QLineEdit#ExplorerPathEdit[invalid=\"true\"] { border: 1px solid %3; }")
            .arg(theme::hex(theme::card(pal)), theme::hex(theme::border(pal)), theme::hex(theme::danger(pal)));
    if (sheet != m_appliedStyle) {
        m_appliedStyle = sheet;
        setStyleSheet(sheet);
    }
}

void ExplorerPanel::retranslateUi()
{
    m_title->setText(tr("Explorer"));
    m_placesHeading->setText(tr("Places").toUpper());
    m_foldersHeading->setText(tr("Folders").toUpper());
    m_refresh->setToolTip(tr("Refresh folders and project status"));
    m_collapse->setToolTip(tr("Hide the panel (Ctrl+B)"));
    m_addPlace->setToolTip(tr("Add a place… (any folder or disk)"));
    m_back->setToolTip(tr("Back (Alt+Left)"));
    m_forward->setToolTip(tr("Forward (Alt+Right)"));
    m_up->setToolTip(tr("Parent folder (Alt+Up)"));
    m_breadcrumb->setToolTip(tr("Click a part of the path to go there. Click the empty space or press F6 to type a path."));
    m_pathEdit->setPlaceholderText(tr("Type a path, e.g. ~/Projects"));
    m_pathEdit->setToolTip(tr("Press Enter to show this folder, Esc to cancel."));
    m_tree->setAccessibleName(tr("Folders"));
    m_places->setAccessibleName(tr("Places"));
    updateEmptyState();
    if (m_places != nullptr && !m_location.isEmpty()) {
        rebuildPlaces();   // the names of the standard places are translated
    }
}

void ExplorerPanel::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::ApplicationPaletteChange) {
        applyStyle();
    }
    QFrame::changeEvent(event);
}

bool ExplorerPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_pathEdit) {
        if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            endPathEdit(true);
            return true;
        }
        if (event->type() == QEvent::FocusOut && static_cast<QFocusEvent*>(event)->reason() != Qt::PopupFocusReason) {
            endPathEdit(false);   // clicking anywhere else leaves the path as it was
        }
    }
    return QFrame::eventFilter(watched, event);
}

// --- places -------------------------------------------------------------------------------------------------------

QList<Place> ExplorerPanel::places() const
{
    return m_places->places();
}

QString ExplorerPanel::detectProjectsFolder() const
{
    const QString configured = m_settings->get<QString>(keys::kExplorerProjectsFolder);
    if (!configured.isEmpty() && dirExists(configured)) {
        return cleanAbsolute(configured);
    }
    const QDir home(QDir::homePath());
    for (const QLatin1String name : kProjectFolderNames) {
        const QString candidate = home.filePath(name);
        if (dirExists(candidate)) {
            return cleanAbsolute(candidate);
        }
    }
    return {};
}

QList<Place> ExplorerPanel::buildPlaces() const
{
    QList<Place> result;
    QStringList seen;
    const auto add = [&](const QString& name, const QString& icon, const QString& path, bool starred, bool custom) {
        const QString clean = cleanAbsolute(path);
        if (path.isEmpty() || seen.contains(clean)) {
            return;
        }
        // The standard places exist only when the folder does; a place the user added stays even when its disk is
        // away at the moment (it is not touched here, so a stale network mount cannot hang the program).
        if (!custom && !dirExists(clean)) {
            return;
        }
        seen.append(clean);
        result.append(Place{name, icon, clean, starred, custom});
    };

    add(tr("Home folder"), QStringLiteral("go-home"), QDir::homePath(), false, false);
    if (!m_projectsFolder.isEmpty()) {
        const QString name = QFileInfo(m_projectsFolder).fileName();
        add(name.isEmpty() ? m_projectsFolder : name, QStringLiteral("folder-projects"), m_projectsFolder, true, false);
    }
    add(tr("Documents"), QStringLiteral("folder-documents"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), false, false);
    add(tr("Downloads"), QStringLiteral("folder-download"),
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), false, false);
    for (const Place& volume : std::as_const(m_volumes)) {
        add(volume.name, volume.iconName, volume.path, false, false);
    }
    const QStringList custom = m_settings->get<QStringList>(keys::kExplorerPlaces);
    for (const QString& path : custom) {
        const QString name = QFileInfo(path).fileName();
        add(name.isEmpty() ? QDir::toNativeSeparators(path) : name, QStringLiteral("folder"), path, false, true);
    }
    return result;
}

void ExplorerPanel::rebuildPlaces()
{
    m_places->setPlaces(buildPlaces());
    m_places->setCurrentPath(m_location);
}

void ExplorerPanel::refreshVolumes()
{
    if (m_volumesRunning) {
        return;   // one look at the mount table at a time
    }
    m_volumesRunning = true;
    runAsync(
        this, [] { return discoverVolumes(); },
        [this](const QList<Place>& volumes) {
            m_volumesRunning = false;
            if (volumes != m_volumes) {
                m_volumes = volumes;
                rebuildPlaces();
            }
        });
}

void ExplorerPanel::addPlace()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Add a place"), m_location);
    if (folder.isEmpty()) {
        return;
    }
    const QString clean = cleanAbsolute(folder);
    QStringList custom = m_settings->get<QStringList>(keys::kExplorerPlaces);
    if (!custom.contains(clean)) {
        custom.append(clean);
        m_settings->set(keys::kExplorerPlaces, custom);
    }
    rebuildPlaces();
    emit statusMessage(tr("“%1” was added to the places.").arg(QDir::toNativeSeparators(clean)), kStatusMs);
}

void ExplorerPanel::removePlace(const QString& path)
{
    QStringList custom = m_settings->get<QStringList>(keys::kExplorerPlaces);
    if (custom.removeAll(path) > 0) {
        m_settings->set(keys::kExplorerPlaces, custom);
        rebuildPlaces();
    }
}

void ExplorerPanel::setProjectsFolder(const QString& path)
{
    const QString clean = cleanAbsolute(path);
    m_settings->set(keys::kExplorerProjectsFolder, clean);
    m_projectsFolder = clean;
    rebuildPlaces();
    emit statusMessage(tr("“%1” is now your projects folder.").arg(QDir::toNativeSeparators(clean)), kStatusMs);
}

// --- location and history ----------------------------------------------------------------------------------------

bool ExplorerPanel::canGoUp() const
{
    return !m_location.isEmpty() && QFileInfo(m_location).absolutePath() != m_location;
}

bool ExplorerPanel::setLocation(const QString& folder, bool remember)
{
    const QString clean = cleanAbsolute(folder);
    if (folder.isEmpty() || !QFileInfo(clean).isDir()) {
        return false;
    }
    const bool changed = clean != m_location;
    m_location = clean;
    m_locationReadable = QFileInfo(clean).isReadable();   // once per navigation, not per arriving row
    if (remember && (changed || m_history.isEmpty())) {
        m_history = m_history.mid(0, m_historyIndex + 1);
        if (m_history.isEmpty() || m_history.last() != clean) {
            m_history.append(clean);
        }
        m_historyIndex = m_history.size() - 1;
    }
    if (changed) {
        m_locationLoaded = false;
        m_pendingReveal.clear();
        m_tree->clearSelection();
        m_tree->setCurrentIndex(QModelIndex());
    }
    m_model->setRootPath(clean);
    m_tree->setRootIndex(m_model->index(clean));
    if (changed) {
        // a folder that the model has listed before reports no new "loaded" signal
        m_locationLoaded = !m_model->canFetchMore(m_tree->rootIndex());
    }
    m_breadcrumb->setPath(clean, QDir::cleanPath(QDir::homePath()));
    m_places->setCurrentPath(clean);
    m_settings->set(keys::kExplorerLocation, clean);
    updateNavigationButtons();
    updateEmptyState();
    return true;
}

void ExplorerPanel::goBack()
{
    if (canGoBack()) {
        const qsizetype before = m_historyIndex;
        --m_historyIndex;
        if (!setLocation(m_history.at(m_historyIndex), false)) {
            emit statusMessage(tr("Folder not found: %1").arg(QDir::toNativeSeparators(m_history.at(m_historyIndex))),
                               kStatusMs);
            m_historyIndex = before;   // the buttons must keep pointing at where the panel really is
        }
    }
}

void ExplorerPanel::goForward()
{
    if (canGoForward()) {
        const qsizetype before = m_historyIndex;
        ++m_historyIndex;
        if (!setLocation(m_history.at(m_historyIndex), false)) {
            emit statusMessage(tr("Folder not found: %1").arg(QDir::toNativeSeparators(m_history.at(m_historyIndex))),
                               kStatusMs);
            m_historyIndex = before;   // the buttons must keep pointing at where the panel really is
        }
    }
}

void ExplorerPanel::goUp()
{
    if (canGoUp()) {
        setLocation(QFileInfo(m_location).absolutePath());
    }
}

void ExplorerPanel::updateNavigationButtons()
{
    m_back->setEnabled(canGoBack());
    m_forward->setEnabled(canGoForward());
    m_up->setEnabled(canGoUp());
}

bool ExplorerPanel::dirExists(const QString& path) const
{
    const auto known = m_dirCache.constFind(path);
    if (known != m_dirCache.cend()) {
        return known.value();
    }
    const bool exists = QFileInfo(path).isDir();
    m_dirCache.insert(path, exists);
    return exists;
}

void ExplorerPanel::updateEmptyState()
{
    if (m_tree == nullptr || m_treeStack == nullptr || m_location.isEmpty()) {
        return;
    }
    if (!m_locationReadable) {
        m_emptyHint->setText(tr("This folder cannot be read."));
        m_treeStack->setCurrentWidget(m_emptyHint);
    } else if (m_locationLoaded && m_model->rowCount(m_tree->rootIndex()) == 0) {
        m_emptyHint->setText(tr("No subfolders here."));
        m_treeStack->setCurrentWidget(m_emptyHint);
    } else {
        m_treeStack->setCurrentWidget(m_tree);
    }
}

void ExplorerPanel::revealFolder(const QString& folder)
{
    const QString clean = cleanAbsolute(folder);
    if (clean.isEmpty() || clean == m_location) {
        return;
    }
    const QString prefix = m_location.endsWith(QLatin1Char('/')) ? m_location : m_location + QLatin1Char('/');
    if (!clean.startsWith(prefix) && !setLocation(QFileInfo(clean).absolutePath())) {
        return;
    }
    m_pendingReveal = clean;
    tryReveal();
}

void ExplorerPanel::tryReveal()
{
    if (m_pendingReveal.isEmpty()) {
        return;
    }
    const QModelIndex target = m_model->index(m_pendingReveal);
    if (!target.isValid()) {
        return;
    }
    const QModelIndex root = m_tree->rootIndex();
    for (QModelIndex ancestor = target.parent(); ancestor.isValid() && ancestor != root; ancestor = ancestor.parent()) {
        m_tree->expand(ancestor);
    }
    m_tree->setCurrentIndex(target);
    m_tree->scrollTo(target, QAbstractItemView::EnsureVisible);
    if (!m_model->canFetchMore(target.parent())) {
        m_pendingReveal.clear();   // everything that was going to arrive has arrived
    }
}

void ExplorerPanel::refreshFolder(const QString& folder)
{
    m_cache.invalidate(cleanAbsolute(folder));
}

void ExplorerPanel::setBusy(bool busy)
{
    m_busy = busy;
}

void ExplorerPanel::onWindowActivated()
{
    m_dirCache.clear();   // folders may have appeared or gone while the user was in another program
    m_cache.expireOlderThan(std::chrono::seconds(10));
    m_tree->viewport()->update();   // painting asks the cache again for every row that is out of date
    refreshVolumes();
}

void ExplorerPanel::focusTree()
{
    m_tree->setFocus(Qt::OtherFocusReason);
}

void ExplorerPanel::refreshAll()
{
    m_cache.expireOlderThan(std::chrono::milliseconds(0));   // old answers stay on screen until the new ones arrive
    m_tree->viewport()->update();
    refreshVolumes();
    emit statusMessage(tr("Folders and project status refreshed."), 2500);
}

void ExplorerPanel::refreshSelected()
{
    const QString path = selectedPath();
    m_cache.invalidate(path);
    emit statusMessage(tr("Looking at “%1” again…").arg(QFileInfo(path).fileName()), 2500);
}

QString ExplorerPanel::selectedPath() const
{
    const QModelIndex current = m_tree->currentIndex();
    return current.isValid() ? m_model->filePath(current) : m_location;
}

// --- typing a path -------------------------------------------------------------------------------------------------

void ExplorerPanel::ensureCompleter()
{
    if (m_completerReady) {
        return;
    }
    m_completerReady = true;
    auto* completer = new QCompleter(m_pathEdit);
    auto* folders = new QFileSystemModel(completer);   // its own model: the tree's one shows only one location
    folders->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot);
    folders->setRootPath(QString());
    completer->setModel(folders);
    completer->setCaseSensitivity(Qt::CaseSensitive);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    m_pathEdit->setCompleter(completer);
}

void ExplorerPanel::editPath()
{
    ensureCompleter();
    m_pathEdit->setText(QDir::toNativeSeparators(m_location));
    m_pathEdit->setProperty("invalid", false);
    style()->unpolish(m_pathEdit);
    style()->polish(m_pathEdit);
    m_pathStack->setCurrentWidget(m_pathEdit);
    m_pathEdit->setFocus(Qt::ShortcutFocusReason);
    m_pathEdit->selectAll();
}

void ExplorerPanel::endPathEdit(bool returnFocusToTree)
{
    if (m_pathStack->currentWidget() == m_breadcrumb) {
        return;
    }
    m_pathStack->setCurrentWidget(m_breadcrumb);
    if (returnFocusToTree) {
        m_tree->setFocus(Qt::OtherFocusReason);
    }
}

void ExplorerPanel::commitPathEdit()
{
    QString text = m_pathEdit->text().trimmed();
    if (text == QLatin1String("~") || text.startsWith(QLatin1String("~/"))) {
        text = QDir::homePath() + text.mid(1);
    }
    if (text.isEmpty() || !setLocation(QDir(m_location).absoluteFilePath(text))) {
        m_pathEdit->setProperty("invalid", true);
        style()->unpolish(m_pathEdit);
        style()->polish(m_pathEdit);
        emit statusMessage(tr("Folder not found: %1").arg(text), kStatusMs);
        return;
    }
    endPathEdit(true);
}

// --- opening, menus and small actions --------------------------------------------------------------------------

void ExplorerPanel::activate(const QString& path)
{
    if (path.isEmpty()) {
        return;
    }
    if (m_busy) {
        emit statusMessage(tr("An operation is running. Wait until it finishes before opening another project."), 6000);
        return;
    }
    // A double click arrives as click, double click, click: the project must be opened once.
    const int interval = QGuiApplication::styleHints()->mouseDoubleClickInterval();
    if (path == m_lastActivated && m_lastActivatedClock.isValid() && m_lastActivatedClock.elapsed() < interval) {
        return;
    }
    m_lastActivated = path;
    m_lastActivatedClock.start();
    emit folderActivated(path);
}

void ExplorerPanel::onRowClicked(const QModelIndex& index)
{
    const QString path = m_model->filePath(index);
    if (m_tree->isProject(index)) {
        activate(path);   // a project is opened by one click ...
    } else {
        m_tree->setExpanded(index, !m_tree->isExpanded(index));   // ... a plain folder only opens and closes
    }
}

void ExplorerPanel::copyPath(const QString& path)
{
    QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(path));
    emit statusMessage(tr("Path copied to the clipboard."), 2500);
}

void ExplorerPanel::showInFileManager(const QString& path)
{
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        emit statusMessage(tr("Could not open the file manager."), kStatusMs);
    }
}

void ExplorerPanel::showFolderMenu(const QPoint& viewportPosition)
{
    const QModelIndex index = m_tree->indexAt(viewportPosition);
    const QString path = index.isValid() ? m_model->filePath(index) : m_location;
    if (index.isValid()) {
        m_tree->setCurrentIndex(index);
    }
    const FolderInfo info = m_cache.info(path);

    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    QAction* open = menu->addAction(info.isRepository() ? tr("Open as local project")
                                                        : tr("Upload to GitHub as a new project"));
    open->setShortcut(QKeySequence(Qt::Key_Return));
    open->setEnabled(!m_busy);
    QFont boldFont = open->font();
    boldFont.setBold(true);
    open->setFont(boldFont);   // the default action of the row, which Enter performs too
    connect(open, &QAction::triggered, this, [this, path] { activate(path); });

    menu->addSeparator();
    QAction* show = menu->addAction(icons::get(QStringLiteral("folder-open")), tr("Show in file manager"));
    connect(show, &QAction::triggered, this, [this, path] { showInFileManager(path); });
    QAction* copy = menu->addAction(icons::get(QStringLiteral("edit-copy")), tr("Copy path"));
    copy->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    connect(copy, &QAction::triggered, this, [this, path] { copyPath(path); });

    if (!QStandardPaths::findExecutable(QStringLiteral("konsole")).isEmpty()) {
        QAction* terminal = menu->addAction(icons::get(QStringLiteral("utilities-terminal")), tr("Open terminal here"));
        connect(terminal, &QAction::triggered, this, [this, path] {
            // Konsole is the terminal of KDE Plasma; it is started detached in that folder and nothing is typed into it.
            if (!QProcess::startDetached(QStringLiteral("konsole"), {QStringLiteral("--workdir=") + path})) {
                emit statusMessage(tr("The terminal could not be opened."), kStatusMs);
            }
        });
    }

    menu->addSeparator();
    const QList<Place> current = m_places->places();
    const bool isPlace = std::any_of(current.cbegin(), current.cend(), [&](const Place& place) { return place.path == path; });
    if (!isPlace) {
        QAction* add = menu->addAction(icons::get(QStringLiteral("list-add")), tr("Add to places"));
        connect(add, &QAction::triggered, this, [this, path] {
            QStringList custom = m_settings->get<QStringList>(keys::kExplorerPlaces);
            if (!custom.contains(path)) {
                custom.append(path);
                m_settings->set(keys::kExplorerPlaces, custom);
            }
            rebuildPlaces();
            emit statusMessage(tr("“%1” was added to the places.").arg(QDir::toNativeSeparators(path)), kStatusMs);
        });
    }
    QAction* star = menu->addAction(icons::get(QStringLiteral("starred")), tr("Set as projects folder"));
    star->setEnabled(path != m_projectsFolder);
    connect(star, &QAction::triggered, this, [this, path] { setProjectsFolder(path); });

    menu->addSeparator();
    QAction* refresh = menu->addAction(icons::get(QStringLiteral("view-refresh")), tr("Refresh Git state"));
    refresh->setShortcut(QKeySequence(Qt::Key_F5));
    connect(refresh, &QAction::triggered, this, [this, path] {
        m_cache.invalidate(path);
        emit statusMessage(tr("Looking at “%1” again…").arg(QFileInfo(path).fileName()), 2500);
    });

    menu->popup(m_tree->viewport()->mapToGlobal(viewportPosition));
}

void ExplorerPanel::showPlaceMenu(const QString& path, const QPoint& globalPosition)
{
    const QList<Place> current = m_places->places();
    const auto place = std::find_if(current.cbegin(), current.cend(), [&](const Place& entry) { return entry.path == path; });
    const bool custom = place != current.cend() && place->custom;

    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction* star = menu->addAction(icons::get(QStringLiteral("starred")), tr("Set as projects folder"));
    star->setEnabled(path != m_projectsFolder);
    connect(star, &QAction::triggered, this, [this, path] { setProjectsFolder(path); });
    QAction* show = menu->addAction(icons::get(QStringLiteral("folder-open")), tr("Show in file manager"));
    connect(show, &QAction::triggered, this, [this, path] { showInFileManager(path); });
    if (custom) {
        menu->addSeparator();
        QAction* remove = menu->addAction(icons::get(QStringLiteral("list-remove")), tr("Remove from places"));
        connect(remove, &QAction::triggered, this, [this, path] { removePlace(path); });
    }
    menu->popup(globalPosition);
}

} // namespace rl::explorer
