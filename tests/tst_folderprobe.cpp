/*
 * RepoLift — tests of the folder probe (project kind, git state, background cache).
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "core/FolderProbe.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <unistd.h>

using namespace rl;

namespace {

bool writeFile(const QString& path, const QByteArray& content = QByteArray("x\n"))
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

/// A shell script that can be used as "the git program".
bool writeScript(const QString& path, const QByteArray& body)
{
    if (!writeFile(path, "#!/bin/sh\n" + body)) {
        return false;
    }
    return QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

bool git(const QString& folder, const QStringList& arguments)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GIT_CONFIG_GLOBAL"), QStringLiteral("/dev/null"));
    environment.insert(QStringLiteral("GIT_CONFIG_NOSYSTEM"), QStringLiteral("1"));
    for (const char* name : {"GIT_AUTHOR_NAME", "GIT_COMMITTER_NAME"}) {
        environment.insert(QString::fromLatin1(name), QStringLiteral("Test"));
    }
    for (const char* name : {"GIT_AUTHOR_EMAIL", "GIT_COMMITTER_EMAIL"}) {
        environment.insert(QString::fromLatin1(name), QStringLiteral("test@example.invalid"));
    }
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(folder);
    process.start(QStringLiteral("git"), arguments);
    return process.waitForFinished(20000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

/// A repository on branch "main" with one commit.
bool makeRepository(const QString& folder)
{
    return writeFile(folder + QStringLiteral("/README.md"), "# demo\n")
           && writeFile(folder + QStringLiteral("/main.py"), "print('hi')\n")
           && git(folder, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main")})
           && git(folder, {QStringLiteral("add"), QStringLiteral("-A")})
           && git(folder, {QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("first")});
}

/// Pretends that GitHub has `main` at the given commit and that `main` tracks it.
bool setUpstream(const QString& folder, const QString& commit)
{
    return git(folder, {QStringLiteral("remote"), QStringLiteral("add"), QStringLiteral("origin"),
                        QStringLiteral("git@example.invalid:octo/demo.git")})
           && git(folder, {QStringLiteral("config"), QStringLiteral("branch.main.remote"), QStringLiteral("origin")})
           && git(folder, {QStringLiteral("config"), QStringLiteral("branch.main.merge"), QStringLiteral("refs/heads/main")})
           && git(folder, {QStringLiteral("update-ref"), QStringLiteral("refs/remotes/origin/main"), commit});
}

QString headCommit(const QString& folder, const QString& revision = QStringLiteral("HEAD"))
{
    QProcess process;
    process.setWorkingDirectory(folder);
    process.start(QStringLiteral("git"), {QStringLiteral("rev-parse"), revision});
    process.waitForFinished(10000);
    return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}

} // namespace

class FolderProbeTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();

    void plainFolder();
    void kindDetection_data();
    void kindDetection();
    void readmeDetection();
    void dependencyFolderIsNotAProject();
    void missingFolderIsUnreadable();
    void unreadableFolder();

    void statusParsing();
    void repositoryWithoutRemote();
    void repositoryInSyncWithGitHub();
    void changesAreCountedLikeGitStatus();
    void commitsAhead();
    void commitsBehind();
    void branchWithoutUpstreamNeedsPush();
    void emptyRepository();
    void markersDepthDoesNotStartGit();
    void missingGitFallsBackToTheConfigFile();
    void slowGitIsAbandoned();
    void repositoryConfigCannotRunAProgram();
    void cleanFilterInRepositoryConfigIsNotRun();

    void cacheFillsInInTheBackground();
    void cacheInvalidateLooksAgain();
    void cacheKeepsTheOldAnswerWhileRefreshing();
    void cacheDestructionDoesNotWaitForSlowGit();

private:
    QString newFolder(const QString& name)
    {
        const QString path = m_root.filePath(name);
        QDir().mkpath(path);
        return path;
    }

    QTemporaryDir m_root;
};

void FolderProbeTest::initTestCase()
{
    QVERIFY(m_root.isValid());
    if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) {
        QSKIP("git is not installed");
    }
}

void FolderProbeTest::plainFolder()
{
    const QString folder = newFolder(QStringLiteral("plain"));
    QVERIFY(writeFile(folder + QStringLiteral("/notes.txt")));

    const FolderInfo info = probeFolder(folder);
    QVERIFY(info.known());
    QVERIFY(info.readable);
    QCOMPARE(info.git, FolderInfo::Git::None);
    QVERIFY(!info.isProject);
    QVERIFY(!info.isRepository());
    QVERIFY(!info.hasReadme);
    QVERIFY(info.kind.isEmpty());
    QVERIFY(!info.statusKnown);
}

void FolderProbeTest::kindDetection_data()
{
    QTest::addColumn<QStringList>("files");
    QTest::addColumn<QString>("kind");

    QTest::newRow("cmake") << QStringList{QStringLiteral("CMakeLists.txt")} << QStringLiteral("C++");
    QTest::newRow("meson") << QStringList{QStringLiteral("meson.build")} << QStringLiteral("C++");
    QTest::newRow("rust") << QStringList{QStringLiteral("Cargo.toml")} << QStringLiteral("Rust");
    QTest::newRow("go") << QStringList{QStringLiteral("go.mod")} << QStringLiteral("Go");
    QTest::newRow("php") << QStringList{QStringLiteral("composer.json")} << QStringLiteral("PHP");
    QTest::newRow("node") << QStringList{QStringLiteral("package.json")} << QStringLiteral("Node.js");
    QTest::newRow("python requirements") << QStringList{QStringLiteral("requirements.txt")} << QStringLiteral("Python");
    QTest::newRow("python pyproject") << QStringList{QStringLiteral("pyproject.toml")} << QStringLiteral("Python");
    QTest::newRow("platformio wins over cmake")
        << QStringList{QStringLiteral("platformio.ini"), QStringLiteral("CMakeLists.txt")} << QStringLiteral("PlatformIO");
    QTest::newRow("arduino sketch") << QStringList{QStringLiteral("blink.INO")} << QStringLiteral("Arduino");
    QTest::newRow("arch package") << QStringList{QStringLiteral("PKGBUILD")} << QStringLiteral("PKGBUILD");
    QTest::newRow("nothing") << QStringList{QStringLiteral("holiday.jpg")} << QString();
}

void FolderProbeTest::kindDetection()
{
    QFETCH(QStringList, files);
    QFETCH(QString, kind);

    QTemporaryDir dir(m_root.filePath(QStringLiteral("kind-XXXXXX")));
    QVERIFY(dir.isValid());
    for (const QString& file : files) {
        QVERIFY(writeFile(dir.filePath(file)));
    }
    const FolderInfo info = probeFolder(dir.path(), ProbeDepth::Markers);
    QCOMPARE(info.kind, kind);
    QCOMPARE(info.isProject, !kind.isEmpty());
    QCOMPARE(info.git, FolderInfo::Git::None);
}

void FolderProbeTest::readmeDetection()
{
    const QString lower = newFolder(QStringLiteral("readme-lower"));
    QVERIFY(writeFile(lower + QStringLiteral("/readme.rst")));
    QVERIFY(probeFolder(lower, ProbeDepth::Markers).hasReadme);

    const QString upper = newFolder(QStringLiteral("readme-upper"));
    QVERIFY(writeFile(upper + QStringLiteral("/README.md")));
    QVERIFY(probeFolder(upper, ProbeDepth::Markers).hasReadme);

    const QString none = newFolder(QStringLiteral("readme-none"));
    QVERIFY(writeFile(none + QStringLiteral("/main.cpp")));
    QVERIFY(!probeFolder(none, ProbeDepth::Markers).hasReadme);
}

void FolderProbeTest::dependencyFolderIsNotAProject()
{
    // Every package inside node_modules has a package.json - none of them is a project of the user.
    const QString package = newFolder(QStringLiteral("app/node_modules/left-pad"));
    QVERIFY(writeFile(package + QStringLiteral("/package.json")));
    const FolderInfo info = probeFolder(package);
    QVERIFY(!info.isProject);
    QVERIFY(info.kind.isEmpty());
}

void FolderProbeTest::missingFolderIsUnreadable()
{
    const FolderInfo info = probeFolder(m_root.filePath(QStringLiteral("does-not-exist")));
    QVERIFY(!info.readable);
    QVERIFY(!info.isProject);
}

void FolderProbeTest::unreadableFolder()
{
    if (geteuid() == 0) {
        QSKIP("root can read every folder");
    }
    const QString folder = newFolder(QStringLiteral("locked"));
    QVERIFY(QFile::setPermissions(folder, QFileDevice::WriteOwner));
    const FolderInfo info = probeFolder(folder);
    QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QVERIFY(!info.readable);
}

void FolderProbeTest::statusParsing()
{
    FolderInfo info;
    applyGitStatus(info, QStringLiteral("# branch.oid 1234567890abcdef\n"
                                        "# branch.head feature/login\n"
                                        "# branch.upstream origin/feature/login\n"
                                        "# branch.ab +3 -2\n"
                                        "1 .M N... 100644 100644 100644 aaaa bbbb src/a.cpp\n"
                                        "2 R. N... 100644 100644 100644 aaaa bbbb R100 new.cpp\told.cpp\n"
                                        "u UU N... 100644 100644 100644 100644 aaaa bbbb cccc conflict.cpp\n"
                                        "? notes.txt\n"));
    QVERIFY(info.statusKnown);
    QCOMPARE(info.branch, QStringLiteral("feature/login"));
    QVERIFY(!info.detached);
    QVERIFY(info.hasCommits);
    QVERIFY(info.hasUpstream);
    QCOMPARE(info.ahead, 3);
    QCOMPARE(info.behind, 2);
    QCOMPARE(info.changes, 4);

    FolderInfo detached;
    applyGitStatus(detached, QStringLiteral("# branch.oid abcdef\n# branch.head (detached)\n"));
    QVERIFY(detached.detached);
    QVERIFY(detached.branch.isEmpty());
    QVERIFY(!detached.hasUpstream);
    QCOMPARE(detached.changes, 0);

    FolderInfo fresh;
    applyGitStatus(fresh, QStringLiteral("# branch.oid (initial)\n# branch.head main\n? first.txt\n"));
    QVERIFY(!fresh.hasCommits);
    QCOMPARE(fresh.branch, QStringLiteral("main"));
    QCOMPARE(fresh.changes, 1);

    // calling it again replaces the old numbers instead of adding to them
    applyGitStatus(info, QStringLiteral("# branch.oid abc\n# branch.head main\n"));
    QCOMPARE(info.changes, 0);
    QCOMPARE(info.ahead, 0);
    QVERIFY(!info.hasUpstream);
}

void FolderProbeTest::repositoryWithoutRemote()
{
    const QString folder = newFolder(QStringLiteral("local-only"));
    QVERIFY(makeRepository(folder));

    const FolderInfo info = probeFolder(folder);
    QCOMPARE(info.git, FolderInfo::Git::LocalOnly);
    QVERIFY(info.isProject);
    QVERIFY(info.statusKnown);
    QCOMPARE(info.branch, QStringLiteral("main"));
    QVERIFY(info.hasCommits);
    QCOMPARE(info.changes, 0);
    QVERIFY(info.kind.isEmpty());   // main.py alone is no project marker
    QVERIFY(info.hasReadme);
    QVERIFY(!info.needsPush());
}

void FolderProbeTest::repositoryInSyncWithGitHub()
{
    const QString folder = newFolder(QStringLiteral("in-sync"));
    QVERIFY(makeRepository(folder));
    QVERIFY(setUpstream(folder, headCommit(folder)));

    const FolderInfo info = probeFolder(folder);
    QCOMPARE(info.git, FolderInfo::Git::WithRemote);
    QVERIFY(info.hasUpstream);
    QCOMPARE(info.ahead, 0);
    QCOMPARE(info.behind, 0);
    QCOMPARE(info.changes, 0);
    QVERIFY(!info.needsPush());
}

void FolderProbeTest::changesAreCountedLikeGitStatus()
{
    const QString folder = newFolder(QStringLiteral("dirty"));
    QVERIFY(makeRepository(folder));
    QVERIFY(writeFile(folder + QStringLiteral("/main.py"), "print('changed')\n"));
    QVERIFY(writeFile(folder + QStringLiteral("/new1.txt")));
    // two untracked files inside one new folder count as two changes (the "Local project" page lists them one by one)
    QVERIFY(writeFile(folder + QStringLiteral("/fresh/a.txt")));
    QVERIFY(writeFile(folder + QStringLiteral("/fresh/b.txt")));

    const FolderInfo info = probeFolder(folder);
    QVERIFY(info.statusKnown);
    QCOMPARE(info.changes, 4);
}

void FolderProbeTest::commitsAhead()
{
    const QString folder = newFolder(QStringLiteral("ahead"));
    QVERIFY(makeRepository(folder));
    const QString published = headCommit(folder);
    QVERIFY(writeFile(folder + QStringLiteral("/two.txt")));
    QVERIFY(git(folder, {QStringLiteral("add"), QStringLiteral("-A")}));
    QVERIFY(git(folder, {QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("two")}));
    QVERIFY(setUpstream(folder, published));

    const FolderInfo info = probeFolder(folder);
    QCOMPARE(info.ahead, 1);
    QCOMPARE(info.behind, 0);
    QVERIFY(info.needsPush());
}

void FolderProbeTest::commitsBehind()
{
    const QString folder = newFolder(QStringLiteral("behind"));
    QVERIFY(makeRepository(folder));
    const QString first = headCommit(folder);
    // a commit that only GitHub has: make it on a side branch and let origin/main point to it
    QVERIFY(git(folder, {QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("side")}));
    QVERIFY(writeFile(folder + QStringLiteral("/remote-only.txt")));
    QVERIFY(git(folder, {QStringLiteral("add"), QStringLiteral("-A")}));
    QVERIFY(git(folder, {QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("theirs")}));
    const QString theirs = headCommit(folder);
    QVERIFY(git(folder, {QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main")}));
    QVERIFY(setUpstream(folder, theirs));
    QVERIFY(!first.isEmpty());

    const FolderInfo info = probeFolder(folder);
    QCOMPARE(info.ahead, 0);
    QCOMPARE(info.behind, 1);
    QVERIFY(!info.needsPush());
}

void FolderProbeTest::branchWithoutUpstreamNeedsPush()
{
    const QString folder = newFolder(QStringLiteral("no-upstream"));
    QVERIFY(makeRepository(folder));
    QVERIFY(git(folder, {QStringLiteral("remote"), QStringLiteral("add"), QStringLiteral("origin"),
                         QStringLiteral("git@example.invalid:octo/demo.git")}));

    const FolderInfo info = probeFolder(folder);
    QCOMPARE(info.git, FolderInfo::Git::WithRemote);
    QVERIFY(!info.hasUpstream);
    QVERIFY(info.needsPush());
}

void FolderProbeTest::emptyRepository()
{
    const QString folder = newFolder(QStringLiteral("empty-repo"));
    QVERIFY(git(folder, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main")}));
    QVERIFY(writeFile(folder + QStringLiteral("/a.txt")));

    const FolderInfo info = probeFolder(folder);
    QVERIFY(info.isRepository());
    QVERIFY(info.statusKnown);
    QVERIFY(!info.hasCommits);
    QCOMPARE(info.changes, 1);
    QVERIFY(!info.needsPush());
}

void FolderProbeTest::markersDepthDoesNotStartGit()
{
    const QString folder = newFolder(QStringLiteral("markers-only"));
    QVERIFY(makeRepository(folder));
    const QString marker = m_root.filePath(QStringLiteral("git-was-started"));
    const QString script = m_root.filePath(QStringLiteral("spy-git.sh"));
    QVERIFY(writeScript(script, "touch '" + marker.toUtf8() + "'\nexit 1\n"));

    ProbeOptions options;
    options.gitProgram = script;
    const FolderInfo info = probeFolder(folder, ProbeDepth::Markers, options);
    QVERIFY(info.isRepository());
    QVERIFY(!info.statusKnown);
    QVERIFY(!QFileInfo::exists(marker));
    QCOMPARE(info.git, FolderInfo::Git::LocalOnly);   // learned from .git/config
    QCOMPARE(info.branch, QStringLiteral("main"));    // learned from .git/HEAD
}

void FolderProbeTest::missingGitFallsBackToTheConfigFile()
{
    const QString folder = newFolder(QStringLiteral("no-git-program"));
    QVERIFY(makeRepository(folder));
    QVERIFY(git(folder, {QStringLiteral("remote"), QStringLiteral("add"), QStringLiteral("origin"),
                         QStringLiteral("git@example.invalid:octo/demo.git")}));

    ProbeOptions options;
    options.gitProgram = m_root.filePath(QStringLiteral("no-such-git"));
    const FolderInfo info = probeFolder(folder, ProbeDepth::Git, options);
    QCOMPARE(info.git, FolderInfo::Git::WithRemote);
    QVERIFY(info.isProject);
    QVERIFY(!info.statusKnown);   // honest: the changes are unknown, not zero
    QCOMPARE(info.changes, 0);
    QCOMPARE(info.branch, QStringLiteral("main"));
}

void FolderProbeTest::slowGitIsAbandoned()
{
    const QString folder = newFolder(QStringLiteral("slow"));
    QVERIFY(makeRepository(folder));
    const QString script = m_root.filePath(QStringLiteral("slow-git.sh"));
    QVERIFY(writeScript(script, "sleep 30\n"));

    ProbeOptions options;
    options.gitProgram = script;
    options.gitTimeoutMs = 300;
    QElapsedTimer timer;
    timer.start();
    const FolderInfo info = probeFolder(folder, ProbeDepth::Git, options);
    QVERIFY2(timer.elapsed() < 5000, "the probe must give up when git is too slow");
    QVERIFY(info.isRepository());
    QVERIFY(!info.statusKnown);
}

void FolderProbeTest::repositoryConfigCannotRunAProgram()
{
    const QString folder = newFolder(QStringLiteral("hostile"));
    QVERIFY(makeRepository(folder));
    const QString marker = m_root.filePath(QStringLiteral("hook-ran"));
    const QString hook = m_root.filePath(QStringLiteral("fsmonitor-hook.sh"));
    QVERIFY(writeScript(hook, "touch '" + marker.toUtf8() + "'\nprintf '\\0'\n"));
    QVERIFY(git(folder, {QStringLiteral("config"), QStringLiteral("core.fsmonitor"), hook}));

    // Control: a plain "git status" does start the hook of this repository ...
    QVERIFY(git(folder, {QStringLiteral("status"), QStringLiteral("--porcelain")}));
    if (!QFileInfo::exists(marker)) {
        QSKIP("this git version does not start the hook anyway");
    }
    QVERIFY(QFile::remove(marker));

    // ... while looking at the folder with the probe must not.
    const FolderInfo info = probeFolder(folder);
    QVERIFY2(!info.statusKnown, "a repository that names a program in its config is not asked for its status at all");
    QVERIFY(info.isRepository());   // what the files tell is still shown
    QVERIFY2(!QFileInfo::exists(marker), "a repository must not be able to run a program because it was looked at");
}

void FolderProbeTest::cleanFilterInRepositoryConfigIsNotRun()
{
    const QString folder = newFolder(QStringLiteral("filter"));
    QVERIFY(makeRepository(folder));
    const QString marker = m_root.filePath(QStringLiteral("filter-ran"));
    const QString filter = m_root.filePath(QStringLiteral("clean-filter.sh"));
    QVERIFY(writeScript(filter, "touch '" + marker.toUtf8() + "'\ncat\n"));
    QVERIFY(writeFile(folder + QStringLiteral("/.gitattributes"), "*.txt filter=evil\n"));
    QVERIFY(git(folder, {QStringLiteral("config"), QStringLiteral("filter.evil.clean"), filter}));
    QVERIFY(writeFile(folder + QStringLiteral("/tracked.txt"), "changed\n"));

    const FolderInfo info = probeFolder(folder);
    QVERIFY2(!QFileInfo::exists(marker), "a clean filter named by the repository must not be started by a look");
    QVERIFY(!info.statusKnown);
    QVERIFY(info.isRepository());
}

void FolderProbeTest::cacheFillsInInTheBackground()
{
    const QString folder = newFolder(QStringLiteral("cached"));
    QVERIFY(makeRepository(folder));
    QVERIFY(writeFile(folder + QStringLiteral("/extra.txt")));

    FolderInfoCache cache;
    QSignalSpy updated(&cache, &FolderInfoCache::updated);
    const FolderInfo first = cache.info(folder);
    QVERIFY(!first.known());   // nothing is known yet - and the call returned at once
    QVERIFY(!cache.peek(folder).known());
    QVERIFY(updated.wait(10000));
    QCOMPARE(updated.first().first().toString(), folder);

    const FolderInfo second = cache.info(folder);
    QVERIFY(second.known());
    QCOMPARE(second.git, FolderInfo::Git::LocalOnly);
    QCOMPARE(second.changes, 1);
    QCOMPARE(cache.peek(folder), second);
    QCOMPARE(updated.count(), 1);   // a fresh answer is not asked for again
}

void FolderProbeTest::cacheInvalidateLooksAgain()
{
    const QString folder = newFolder(QStringLiteral("invalidate"));
    QVERIFY(makeRepository(folder));

    FolderInfoCache cache;
    QSignalSpy updated(&cache, &FolderInfoCache::updated);
    (void)cache.info(folder);
    QVERIFY(updated.wait(10000));
    QCOMPARE(cache.peek(folder).changes, 0);

    QVERIFY(writeFile(folder + QStringLiteral("/later.txt")));
    cache.invalidate(folder);
    QVERIFY(updated.wait(10000));
    QCOMPARE(cache.peek(folder).changes, 1);
}

void FolderProbeTest::cacheKeepsTheOldAnswerWhileRefreshing()
{
    const QString folder = newFolder(QStringLiteral("stale"));
    QVERIFY(makeRepository(folder));

    FolderInfoCache cache;
    cache.setLifetime(std::chrono::milliseconds(0));   // every answer is out of date at once
    QSignalSpy updated(&cache, &FolderInfoCache::updated);
    (void)cache.info(folder);
    QVERIFY(updated.wait(10000));

    QVERIFY(writeFile(folder + QStringLiteral("/more.txt")));
    const FolderInfo old = cache.info(folder);   // out of date: still returned, and a new look is started
    QVERIFY(old.known());
    QCOMPARE(old.changes, 0);
    QVERIFY(updated.wait(10000));
    QCOMPARE(cache.peek(folder).changes, 1);
}

void FolderProbeTest::cacheDestructionDoesNotWaitForSlowGit()
{
    const QString folder = newFolder(QStringLiteral("closing"));
    QVERIFY(makeRepository(folder));
    const QString script = m_root.filePath(QStringLiteral("hanging-git.sh"));
    QVERIFY(writeScript(script, "sleep 30\n"));

    auto* cache = new FolderInfoCache;
    ProbeOptions options;
    options.gitProgram = script;
    options.gitTimeoutMs = 60000;
    cache->setOptions(options);
    (void)cache->info(folder);
    QTest::qWait(400);   // the worker is now waiting for the "git" that never answers

    QElapsedTimer timer;
    timer.start();
    delete cache;
    QVERIFY2(timer.elapsed() < 3000, "closing the window must not wait for a hanging git");
}

QTEST_GUILESS_MAIN(FolderProbeTest)
#include "tst_folderprobe.moc"
