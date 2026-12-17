/*
 * RepoLift — folder probe implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "core/FolderProbe.hpp"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QtConcurrent>

#include <algorithm>
#include <vector>

namespace rl {

namespace {

constexpr int kMaxListedEntries = 4000;     // a folder with more entries than this is a data folder, not a project
constexpr int kMaxCachedFolders = 4000;
constexpr qint64 kMaxConfigBytes = 1 << 20;  // a git config is a few lines; never read more than 1 MiB of one
constexpr int kMaxParallelProbes = 3;

/// File systems that live on another computer: a dead server must never make a probe hang on them.
constexpr QLatin1String kNetworkFileSystems[] = {
    QLatin1String("nfs"),        QLatin1String("nfs4"),          QLatin1String("cifs"),
    QLatin1String("smb3"),       QLatin1String("smbfs"),         QLatin1String("afs"),
    QLatin1String("ceph"),       QLatin1String("glusterfs"),     QLatin1String("9p"),
    QLatin1String("davfs"),      QLatin1String("fuse.sshfs"),    QLatin1String("fuse.davfs"),
    QLatin1String("fuse.rclone"), QLatin1String("fuse.s3fs"),    QLatin1String("fuse.curlftpfs"),
    QLatin1String("fuse.gvfsd-fuse"), QLatin1String("fuse.kio-fuse"),
};

bool onNetworkFileSystem(const QString& path)
{
    const QString type = QString::fromLatin1(QStorageInfo(path).fileSystemType()).toLower();
    return std::any_of(std::begin(kNetworkFileSystems), std::end(kNetworkFileSystems),
                       [&type](QLatin1String network) { return type == network; });
}

/// Folders that hold other people's packages: every entry has a package.json, but none of them is "a project".
bool isDependencyFolder(const QString& path)
{
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    return std::any_of(parts.begin(), parts.end(), [](const QString& part) {
        return part == QLatin1String("node_modules") || part == QLatin1String("site-packages")
               || part == QLatin1String("__pycache__");
    });
}

QString detectKind(const QSet<QString>& names, bool hasSketch)
{
    const auto has = [&names](const char* name) { return names.contains(QLatin1String(name)); };
    if (has("platformio.ini")) {
        return QStringLiteral("PlatformIO");
    }
    if (has("CMakeLists.txt") || has("meson.build")) {
        return QStringLiteral("C++");
    }
    if (has("Cargo.toml")) {
        return QStringLiteral("Rust");
    }
    if (has("go.mod")) {
        return QStringLiteral("Go");
    }
    if (has("composer.json")) {
        return QStringLiteral("PHP");
    }
    if (has("package.json")) {
        return QStringLiteral("Node.js");
    }
    if (has("requirements.txt") || has("pyproject.toml") || has("setup.py")) {
        return QStringLiteral("Python");
    }
    if (has("PKGBUILD")) {
        return QStringLiteral("PKGBUILD");
    }
    if (hasSketch) {
        return QStringLiteral("Arduino");
    }
    return {};
}

struct GitOutput {
    bool ok = false;
    QByteArray text;
};

/// Runs `git -C folder <arguments>` for reading. Never blocks longer than `timeoutMs`, gives up when `cancel` is set.
GitOutput runGit(const QString& program, const QString& folder, const QStringList& arguments, int timeoutMs,
                 const std::atomic_bool* cancel)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    environment.remove(QStringLiteral("LANGUAGE"));
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));   // a read-only look: no index.lock
    environment.insert(QStringLiteral("GIT_PAGER"), QStringLiteral("cat"));
    // A shell that was started inside a repository may export these; they would point git at the wrong place.
    for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_COMMON_DIR", "GIT_NAMESPACE"}) {
        environment.remove(QString::fromLatin1(name));
    }
    process.setProcessEnvironment(environment);
    process.setProgram(program);
    // core.fsmonitor=false: the hook named in the repository's own config must not be started by a mere look.
    process.setArguments(QStringList{QStringLiteral("-c"), QStringLiteral("core.fsmonitor=false"), QStringLiteral("-C"),
                                     folder}
                         + arguments);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(QIODevice::ReadOnly);
    if (!process.waitForStarted(3000)) {
        return {};
    }

    QElapsedTimer timer;
    timer.start();
    while (process.state() != QProcess::NotRunning) {
        if ((cancel != nullptr && cancel->load()) || timer.elapsed() > timeoutMs) {
            process.kill();
            process.waitForFinished(1000);
            return {};
        }
        process.waitForFinished(50);
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        return {};
    }
    return {true, process.readAllStandardOutput()};
}

/// Does the git configuration inside `gitDir` define a remote? (A plain file read - no process needed.)
bool configHasRemote(const QString& gitDir)
{
    QFile file(gitDir + QStringLiteral("/config"));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QList<QByteArray> lines = file.read(kMaxConfigBytes).split('\n');
    return std::any_of(lines.begin(), lines.end(), [](const QByteArray& line) {
        const QByteArray header = line.trimmed().toLower();
        return header.startsWith("[remote ") || header.startsWith("[remote\t") || header.startsWith("[remote.");
    });
}

/// Could `git status` start a program that the repository itself names? Clean / smudge filters, "process" filters and
/// an fsmonitor hook come from the repository's own config - which, in a downloaded repository, is somebody else's.
/// (A plain file read; an oversized config is not trusted either.)
bool configNamesPrograms(const QString& gitDir)
{
    QFile file(gitDir + QStringLiteral("/config"));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    if (file.size() > kMaxConfigBytes) {
        return true;
    }
    const QList<QByteArray> lines = file.readAll().split('\n');
    return std::any_of(lines.begin(), lines.end(), [](const QByteArray& line) {
        const QByteArray text = line.trimmed().toLower();
        return text.startsWith("[filter") || text.startsWith("[include") || text.contains("fsmonitor")
               || text.contains("hookspath");
    });
}

/// "refs/heads/main" -> "main"; a detached HEAD gives an empty name.
QString branchFromHeadFile(const QString& gitDir)
{
    QFile file(gitDir + QStringLiteral("/HEAD"));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QString line = QString::fromUtf8(file.readLine(4096)).trimmed();
    static const QString prefix = QStringLiteral("ref: refs/heads/");
    return line.startsWith(prefix) ? line.mid(prefix.size()) : QString();
}

} // namespace

void applyGitStatus(FolderInfo& info, const QString& porcelainV2)
{
    info.statusKnown = true;
    info.branch.clear();
    info.detached = false;
    info.hasCommits = false;
    info.hasUpstream = false;
    info.changes = 0;
    info.ahead = 0;
    info.behind = 0;

    const QStringList lines = porcelainV2.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        if (line.startsWith(QLatin1String("# branch.oid "))) {
            info.hasCommits = line.mid(13).trimmed() != QLatin1String("(initial)");
        } else if (line.startsWith(QLatin1String("# branch.head "))) {
            const QString head = line.mid(14).trimmed();
            if (head == QLatin1String("(detached)")) {
                info.detached = true;
            } else {
                info.branch = head;
            }
        } else if (line.startsWith(QLatin1String("# branch.upstream "))) {
            info.hasUpstream = true;
        } else if (line.startsWith(QLatin1String("# branch.ab "))) {
            const QStringList parts = line.mid(12).trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() == 2) {
                info.ahead = parts.at(0).mid(1).toInt();
                info.behind = parts.at(1).mid(1).toInt();
            }
        } else if (!line.startsWith(QLatin1Char('#'))) {
            ++info.changes;   // "1" ordinary, "2" renamed, "u" conflicted, "?" untracked - one line per file
        }
    }
}

FolderInfo probeFolder(const QString& path, ProbeDepth depth, const ProbeOptions& options,
                       const std::atomic_bool* cancel)
{
    FolderInfo info;
    info.git = FolderInfo::Git::None;

    const QFileInfo folder(path);
    if (!folder.isDir() || !folder.isReadable() || !folder.isExecutable()) {
        info.readable = false;
        return info;
    }
    if (isDependencyFolder(path)) {
        return info;
    }

    QSet<QString> names;
    bool hasSketch = false;
    QDirIterator iterator(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    while (iterator.hasNext() && names.size() < kMaxListedEntries) {
        iterator.next();
        const QString name = iterator.fileName();
        names.insert(name);
        if (name.startsWith(QLatin1String("readme"), Qt::CaseInsensitive)) {
            info.hasReadme = true;
        }
        if (name.endsWith(QLatin1String(".ino"), Qt::CaseInsensitive)) {
            hasSketch = true;
        }
    }
    info.kind = detectKind(names, hasSketch);

    // ".git" is a folder, or a file in a worktree or a submodule.
    const QString dotGit = path + QStringLiteral("/.git");
    const QFileInfo dotGitInfo(dotGit);
    const bool repository = dotGitInfo.exists();
    info.isProject = repository || !info.kind.isEmpty();
    if (!repository) {
        return info;
    }

    // What can be read without starting git: the remote is in the config file, the branch in HEAD.
    const bool plainGitDir = dotGitInfo.isDir();
    info.git = FolderInfo::Git::Unreadable;
    if (plainGitDir) {
        info.git = configHasRemote(dotGit) ? FolderInfo::Git::WithRemote : FolderInfo::Git::LocalOnly;
        info.branch = branchFromHeadFile(dotGit);
        info.detached = info.branch.isEmpty();
    }
    if (depth == ProbeDepth::Markers || (plainGitDir && configNamesPrograms(dotGit)) || onNetworkFileSystem(path)) {
        return info;   // a repository that names programs in its own config is not asked: see configNamesPrograms
    }

    const QString git = options.gitProgram.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("git"))
                                                     : options.gitProgram;
    if (git.isEmpty()) {
        return info;
    }
    const GitOutput status = runGit(git, path,
                                    {QStringLiteral("status"), QStringLiteral("--porcelain=v2"),
                                     QStringLiteral("--branch"), QStringLiteral("--untracked-files=all")},
                                    options.gitTimeoutMs, cancel);
    if (!status.ok) {
        return info;   // "dubious ownership", a timeout, a broken repository: what the files told is all we know
    }
    applyGitStatus(info, QString::fromUtf8(status.text));

    if (!plainGitDir) {
        const GitOutput remotes = runGit(git, path, {QStringLiteral("remote")}, options.gitTimeoutMs, cancel);
        if (!remotes.ok) {
            return info;
        }
        info.git = remotes.text.trimmed().isEmpty() ? FolderInfo::Git::LocalOnly : FolderInfo::Git::WithRemote;
    }
    return info;
}

// --- FolderInfoCache ----------------------------------------------------------------------------------------------

FolderInfoCache::FolderInfoCache(QObject* parent)
    : QObject(parent)
    , m_cancel(std::make_shared<std::atomic_bool>(false))
{
    m_pool.setMaxThreadCount(kMaxParallelProbes);
}

FolderInfoCache::~FolderInfoCache()
{
    // A probe that is waiting for git notices this within 50 ms. A probe stuck in the kernel (a dead network mount)
    // must not freeze the window while it closes: queued work is dropped and the wait is bounded; the worker only
    // owns copies of what it needs, so a straggler can finish on its own.
    m_cancel->store(true);
    m_pool.clear();
    m_pool.waitForDone(500);
}

void FolderInfoCache::setOptions(const ProbeOptions& options)
{
    m_options = options;
}

FolderInfo FolderInfoCache::peek(const QString& path) const
{
    const auto entry = m_entries.constFind(path);
    return entry != m_entries.cend() ? entry->info : FolderInfo{};
}

FolderInfo FolderInfoCache::info(const QString& path)
{
    const auto entry = m_entries.constFind(path);
    if (entry == m_entries.cend()) {
        startProbe(path);
        return {};
    }
    if (entry->stale || std::chrono::steady_clock::now() - entry->stamp > m_lifetime) {
        startProbe(path);
    }
    return entry->info;
}

void FolderInfoCache::startProbe(const QString& path)
{
    if (m_pending.contains(path)) {
        return;
    }
    m_pending.insert(path);

    auto* watcher = new QFutureWatcher<FolderInfo>(this);
    connect(watcher, &QFutureWatcher<FolderInfo>::finished, this, [this, watcher, path] {
        const FolderInfo result = watcher->result();
        watcher->deleteLater();
        m_pending.remove(path);

        const auto known = m_entries.constFind(path);
        const bool changed = known == m_entries.cend() || known->info != result;
        m_entries.insert(path, Entry{result, std::chrono::steady_clock::now(), false});
        trim();
        if (m_dirty.remove(path)) {
            startProbe(path);   // the folder changed while git was looking: look again
        }
        if (changed) {
            emit updated(path);
        }
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [path, options = m_options, cancel = m_cancel] {
        return probeFolder(path, ProbeDepth::Git, options, cancel.get());
    }));
}

void FolderInfoCache::invalidate(const QString& path)
{
    if (m_pending.contains(path)) {
        m_dirty.insert(path);
    } else if (m_entries.contains(path)) {
        startProbe(path);   // the old answer stays visible until the new one arrives
    }
}

void FolderInfoCache::expireOlderThan(std::chrono::milliseconds age)
{
    const auto limit = std::chrono::steady_clock::now() - age;
    for (auto entry = m_entries.begin(); entry != m_entries.end(); ++entry) {
        if (entry->stamp < limit) {
            entry->stale = true;
        }
    }
}

void FolderInfoCache::clear()
{
    m_entries.clear();
    m_dirty.unite(m_pending);   // probes that are running started before this call: ask again when they are done
}

void FolderInfoCache::trim()
{
    if (m_entries.size() <= kMaxCachedFolders) {
        return;
    }
    std::vector<std::pair<std::chrono::steady_clock::time_point, QString>> byAge;
    byAge.reserve(static_cast<std::size_t>(m_entries.size()));
    for (auto entry = m_entries.cbegin(); entry != m_entries.cend(); ++entry) {
        byAge.emplace_back(entry->stamp, entry.key());
    }
    std::sort(byAge.begin(), byAge.end());
    const std::size_t drop = byAge.size() / 4;   // forget the oldest quarter
    for (std::size_t index = 0; index < drop; ++index) {
        m_entries.remove(byAge[index].second);
    }
}

} // namespace rl
