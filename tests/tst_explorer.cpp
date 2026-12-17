/*
 * RepoLift — tests of the Explorer panel pieces and the project strip.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "core/FolderProbe.hpp"
#include "core/Settings.hpp"
#include "ui/explorer/ExplorerPanel.hpp"
#include "ui/explorer/ExplorerStyle.hpp"
#include "ui/explorer/PlaceList.hpp"
#include "ui/widgets/ProjectStrip.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace rl;
using namespace rl::explorer;

namespace {

QString g_home;   ///< the throw-away home folder of this test run

bool makeDir(const QString& path)
{
    return QDir().mkpath(path);
}

bool touch(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("x") == 1;
}

FolderInfo repo(int changes, int ahead, int behind)
{
    FolderInfo info;
    info.git = FolderInfo::Git::WithRemote;
    info.isProject = true;
    info.statusKnown = true;
    info.hasCommits = true;
    info.hasUpstream = true;
    info.branch = QStringLiteral("main");
    info.changes = changes;
    info.ahead = ahead;
    info.behind = behind;
    return info;
}

} // namespace

class TstExplorer : public QObject {
    Q_OBJECT
private slots:
    void pillsDescribeTheState();
    void metaLineNamesKindAndBranch();
    void placeListRoundTrip();
    void panelRejectsNonFolders();
    void panelHistory();
    void panelRemembersLocation();
    void panelHasHomeAndProjectsPlace();
    void panelRevealOpensParents();
    void stripShowsFolderAndChips();
};

void TstExplorer::pillsDescribeTheState()
{
    const QPalette palette;

    const QList<Pill> changed = pillsFor(repo(3, 0, 0), palette);
    QCOMPARE(changed.size(), 1);
    QVERIFY(changed.first().text.contains(QLatin1Char('3')));

    const QList<Pill> both = pillsFor(repo(2, 4, 1), palette);
    QCOMPARE(both.size(), 3);
    QVERIFY(both.at(1).text.contains(QLatin1Char('4')));
    QVERIFY(both.at(2).text.contains(QLatin1Char('1')));

    const QList<Pill> clean = pillsFor(repo(0, 0, 0), palette);
    QCOMPARE(clean.size(), 1);
    QCOMPARE(clean.first().text, QStringLiteral("up to date"));

    FolderInfo plain;
    plain.git = FolderInfo::Git::None;
    const QList<Pill> none = pillsFor(plain, palette);
    QCOMPARE(none.size(), 1);
    QCOMPARE(none.first().text, QStringLiteral("no Git"));

    FolderInfo local = repo(0, 0, 0);
    local.git = FolderInfo::Git::LocalOnly;
    local.hasUpstream = false;
    QCOMPARE(pillsFor(local, palette).first().text, QStringLiteral("local only"));

    FolderInfo unsent = repo(0, 0, 0);
    unsent.hasUpstream = false;   // a branch GitHub has never seen
    QVERIFY(pillsFor(unsent, palette).first().text.startsWith(QStringLiteral("↑")));

    for (const Pill& pill : both) {
        QVERIFY(!pill.toolTip.isEmpty());
    }
}

void TstExplorer::metaLineNamesKindAndBranch()
{
    FolderInfo info = repo(0, 0, 0);
    info.kind = QStringLiteral("Python");
    QCOMPARE(metaLine(info), QStringLiteral("Python · main"));

    info.kind.clear();
    QCOMPARE(metaLine(info), QStringLiteral("main"));

    info.detached = true;
    info.branch.clear();
    QCOMPARE(metaLine(info), QStringLiteral("detached HEAD"));

    FolderInfo plain;
    plain.git = FolderInfo::Git::None;
    QVERIFY(metaLine(plain).isEmpty());
    plain.kind = QStringLiteral("C++");
    QCOMPARE(metaLine(plain), QStringLiteral("C++"));
}

void TstExplorer::placeListRoundTrip()
{
    PlaceList list;
    const QList<Place> places = {
        {QStringLiteral("Home"), QStringLiteral("go-home"), g_home, false, false},
        {QStringLiteral("Projects"), QStringLiteral("folder-projects"), g_home + QStringLiteral("/Projects"), true, false},
        {QStringLiteral("Mine"), QStringLiteral("folder"), g_home + QStringLiteral("/Mine"), false, true},
    };
    list.setPlaces(places);
    QCOMPARE(list.places(), places);

    list.setCurrentPath(g_home + QStringLiteral("/Projects"));
    QVERIFY(list.currentItem() != nullptr);
    QCOMPARE(list.currentRow(), 1);
    list.setCurrentPath(g_home + QStringLiteral("/nowhere"));   // not a place: nothing is marked
    QVERIFY(list.currentRow() < 0 || list.currentItem() == nullptr || !list.currentItem()->isSelected());
}

void TstExplorer::panelRejectsNonFolders()
{
    Settings settings;
    ExplorerPanel panel(&settings);
    const QString before = panel.location();
    QVERIFY(!panel.setLocation(g_home + QStringLiteral("/does-not-exist")));
    QCOMPARE(panel.location(), before);

    QVERIFY(touch(g_home + QStringLiteral("/file.txt")));
    QVERIFY(!panel.setLocation(g_home + QStringLiteral("/file.txt")));
    QCOMPARE(panel.location(), before);
}

void TstExplorer::panelHistory()
{
    QVERIFY(makeDir(g_home + QStringLiteral("/a/b")));
    Settings settings;
    ExplorerPanel panel(&settings);

    QVERIFY(panel.setLocation(g_home + QStringLiteral("/a")));
    QVERIFY(panel.setLocation(g_home + QStringLiteral("/a/b")));
    QVERIFY(panel.canGoBack());
    QVERIFY(!panel.canGoForward());

    panel.goBack();
    QCOMPARE(panel.location(), QDir::cleanPath(g_home + QStringLiteral("/a")));
    QVERIFY(panel.canGoForward());

    panel.goForward();
    QCOMPARE(panel.location(), QDir::cleanPath(g_home + QStringLiteral("/a/b")));

    QVERIFY(panel.canGoUp());
    panel.goUp();
    QCOMPARE(panel.location(), QDir::cleanPath(g_home + QStringLiteral("/a")));

    // going to the folder that is already shown keeps the forward history ...
    panel.goBack();
    QVERIFY(panel.canGoForward());
    QVERIFY(panel.setLocation(panel.location()));
    QVERIFY(panel.canGoForward());
    // ... a new place drops it
    QVERIFY(panel.setLocation(g_home + QStringLiteral("/a")));
    QVERIFY(!panel.canGoForward());

    // a history entry that no longer exists leaves the buttons where they were
    QVERIFY(makeDir(g_home + QStringLiteral("/gone")));
    QVERIFY(panel.setLocation(g_home + QStringLiteral("/gone")));
    QVERIFY(panel.setLocation(g_home + QStringLiteral("/a")));
    QVERIFY(QDir(g_home + QStringLiteral("/gone")).removeRecursively());
    panel.goBack();
    QCOMPARE(panel.location(), QDir::cleanPath(g_home + QStringLiteral("/a")));
    QVERIFY(panel.canGoBack());
    QVERIFY(!panel.canGoForward());
}

void TstExplorer::panelRemembersLocation()
{
    QVERIFY(makeDir(g_home + QStringLiteral("/remember/me")));
    {
        Settings settings;
        ExplorerPanel panel(&settings);
        QVERIFY(panel.setLocation(g_home + QStringLiteral("/remember/me")));
    }
    Settings settings;
    ExplorerPanel panel(&settings);
    QCOMPARE(panel.location(), QDir::cleanPath(g_home + QStringLiteral("/remember/me")));

    // the saved folder is gone: the panel falls back to a folder that exists
    QVERIFY(QDir(g_home + QStringLiteral("/remember")).removeRecursively());
    ExplorerPanel again(&settings);
    QVERIFY(QFileInfo(again.location()).isDir());
}

void TstExplorer::panelHasHomeAndProjectsPlace()
{
    QVERIFY(makeDir(g_home + QStringLiteral("/Projects")));
    Settings settings;
    ExplorerPanel panel(&settings);
    const QList<Place> places = panel.places();
    QVERIFY(!places.isEmpty());

    bool home = false;
    bool starred = false;
    for (const Place& place : places) {
        home = home || QDir::cleanPath(place.path) == QDir::cleanPath(g_home);
        if (place.starred) {
            starred = true;
            QCOMPARE(QDir::cleanPath(place.path), QDir::cleanPath(g_home + QStringLiteral("/Projects")));
        }
    }
    QVERIFY(home);
    QVERIFY2(starred, "a folder called Projects in the home folder is the projects folder");
    QCOMPARE(QDir::cleanPath(panel.projectsFolder()), QDir::cleanPath(g_home + QStringLiteral("/Projects")));
}

void TstExplorer::panelRevealOpensParents()
{
    QVERIFY(makeDir(g_home + QStringLiteral("/Projects/deep/er/project")));
    Settings settings;
    ExplorerPanel panel(&settings);
    QVERIFY(panel.setLocation(g_home + QStringLiteral("/Projects")));
    panel.show();
    panel.revealFolder(g_home + QStringLiteral("/Projects/deep/er/project"));
    QTest::qWait(300);   // the model lists the folders on a worker thread
    QCOMPARE(QDir::cleanPath(panel.location()), QDir::cleanPath(g_home + QStringLiteral("/Projects")));
    // a folder outside the shown location moves the panel there
    QVERIFY(makeDir(g_home + QStringLiteral("/Elsewhere/x")));
    panel.revealFolder(g_home + QStringLiteral("/Elsewhere/x"));
    QTest::qWait(300);
    QVERIFY(panel.isVisible());
}

void TstExplorer::stripShowsFolderAndChips()
{
    ProjectStrip strip;
    strip.setEmptyText(QStringLiteral("Nothing"), QStringLiteral("Choose one"));
    QVERIFY(strip.isEmpty());

    QVERIFY(makeDir(g_home + QStringLiteral("/Projects/my-app")));
    strip.setFolder(g_home + QStringLiteral("/Projects/my-app"));
    QVERIFY(!strip.isEmpty());
    QCOMPARE(strip.nameText(), QStringLiteral("my-app"));
    QVERIFY(strip.pathText().endsWith(QStringLiteral("Projects/my-app")));
    QVERIFY2(strip.pathText().startsWith(QStringLiteral("~")), "the home folder is shown as ~");

    strip.setChips({{QStringLiteral("C++"), QStringLiteral("evidence"), "info"},
                    {QStringLiteral("No README"), QString(), "neutral"}});
    QCOMPARE(strip.chipTexts(), (QStringList{QStringLiteral("C++"), QStringLiteral("No README")}));

    strip.clearFolder();
    QVERIFY(strip.isEmpty());
    QVERIFY(strip.chipTexts().isEmpty());
}

int main(int argc, char* argv[])
{
    QTemporaryDir home;
    if (!home.isValid()) {
        return 2;
    }
    g_home = QDir::cleanPath(home.path());
    qputenv("HOME", g_home.toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (g_home + QStringLiteral("/.config")).toLocal8Bit());
    qputenv("XDG_CACHE_HOME", (g_home + QStringLiteral("/.cache")).toLocal8Bit());
    qputenv("XDG_DATA_HOME", (g_home + QStringLiteral("/.local/share")).toLocal8Bit());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("RepoLiftTest"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_explorer"));
    TstExplorer test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_explorer.moc"
