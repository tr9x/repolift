/*
 * RepoLift — what the Explorer panel knows about a folder: the kind of project, whether it is a git
 * repository and, if so, its branch and how far it is from GitHub.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <chrono>
#include <memory>

namespace rl {

struct FolderInfo {
    enum class Git {
        Unknown,      ///< not looked at yet
        None,         ///< no repository (or the folder cannot be read - see `readable`)
        Unreadable,   ///< a repository whose details could not be read (no git, "dubious ownership", a worktree ...)
        LocalOnly,    ///< a repository without any remote
        WithRemote,   ///< a repository with at least one remote
    };

    Git git = Git::Unknown;
    bool readable = true;     ///< false when the folder could not be listed (no permission)
    bool isProject = false;   ///< a git repository, or a folder with a recognised project file
    bool hasReadme = false;
    QString kind;             ///< "Python", "C++", "PHP" ... (proper names, never translated); empty when unknown

    // Filled in only when git could be asked (`statusKnown`).
    bool statusKnown = false;
    QString branch;           ///< empty when HEAD is detached
    bool detached = false;
    bool hasCommits = false;
    bool hasUpstream = false;
    int changes = 0;          ///< changed + untracked files, counted like the "Local project" page does
    int ahead = 0;            ///< commits that exist only on this computer
    int behind = 0;           ///< commits that exist only on GitHub

    [[nodiscard]] bool operator==(const FolderInfo&) const = default;

    [[nodiscard]] bool known() const { return git != Git::Unknown; }
    [[nodiscard]] bool isRepository() const
    {
        return git == Git::Unreadable || git == Git::LocalOnly || git == Git::WithRemote;
    }
    /// A repository with a remote that has commits GitHub does not have (or a branch GitHub has never seen).
    [[nodiscard]] bool needsPush() const
    {
        return git == Git::WithRemote && statusKnown && hasCommits && !detached && (ahead > 0 || !hasUpstream);
    }
};

/// How much a probe looks at.
enum class ProbeDepth {
    Markers,   ///< lists the top level of the folder only (project files, README, .git) - cheap
    Git,       ///< additionally asks git for branch, changes and ahead / behind (read only)
};

struct ProbeOptions {
    QString gitProgram;        ///< empty: "git" is looked up in PATH
    int gitTimeoutMs = 8000;   ///< a slow repository must never keep a worker busy for long
};

/// Blocking; call it from a worker thread. `cancel` (optional) is polled while git runs: when it turns true the
/// probe gives up at once.
///
/// Git is started the way a read-only viewer should start it: no optional locks (so a running commit is never
/// disturbed), no terminal prompts, and no fsmonitor hook from the repository configuration (a downloaded
/// repository must not be able to run a program just because it was looked at).
[[nodiscard]] FolderInfo probeFolder(const QString& path, ProbeDepth depth = ProbeDepth::Git,
                                     const ProbeOptions& options = {}, const std::atomic_bool* cancel = nullptr);

/// Reads the output of `git status --porcelain=v2 --branch` into `info` (exposed for the tests).
void applyGitStatus(FolderInfo& info, const QString& porcelainV2);

/// Probes folders in a few background threads and remembers the answers. Old answers stay visible while a
/// newer one is being fetched, so the explorer never flickers.
class FolderInfoCache : public QObject {
    Q_OBJECT
public:
    explicit FolderInfoCache(QObject* parent = nullptr);
    ~FolderInfoCache() override;

    void setOptions(const ProbeOptions& options);
    void setLifetime(std::chrono::milliseconds lifetime) { m_lifetime = lifetime; }

    /// The cached answer (a default `FolderInfo` while nothing is known). Starts a background probe when there is no
    /// answer yet or the answer is older than the lifetime.
    [[nodiscard]] FolderInfo info(const QString& path);
    /// The cached answer only - never starts a probe (safe to call for every row of a long list).
    [[nodiscard]] FolderInfo peek(const QString& path) const;

    /// The folder changed (a commit, a pull ...): its next `info()` looks again.
    void invalidate(const QString& path);
    /// Every answer older than `age` is treated as out of date (used when the window is activated again).
    void expireOlderThan(std::chrono::milliseconds age);
    void clear();

signals:
    /// A probe finished and the answer differs from the one that was known.
    void updated(const QString& path);

private:
    struct Entry {
        FolderInfo info;
        std::chrono::steady_clock::time_point stamp;
        bool stale = false;
    };

    void startProbe(const QString& path);
    void trim();

    QHash<QString, Entry> m_entries;
    QSet<QString> m_pending;
    QSet<QString> m_dirty;   ///< invalidated while a probe was running: the running answer is already outdated
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_cancel;
    ProbeOptions m_options;
    std::chrono::milliseconds m_lifetime{30000};
};

} // namespace rl
