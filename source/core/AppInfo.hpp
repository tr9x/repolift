/*
 * RepoLift — application-wide constants (name, author, support data, limits).
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QCoreApplication>
#include <QLatin1String>
#include <QString>

#include <cstdint>

namespace rl::app {

inline constexpr QLatin1String kDisplayName{"RepoLift"};
inline constexpr QLatin1String kPackageName{"repolift"};
inline constexpr QLatin1String kOrganization{"Z3r0x30"};

// The author is credited by the handle only, with red square brackets, exactly as required by the branding.
inline constexpr QLatin1String kAuthorHandleHtml{
    "Z3r<span style=\"color:#E53935; font-weight:bold;\">[</span>0x30"
    "<span style=\"color:#E53935; font-weight:bold;\">]</span>"};

// Copyright and license: RepoLift is free software under the GNU General Public License, version 3.
inline constexpr int kCopyrightYear = 2026;   // the year of the first release (not "today")
inline constexpr QLatin1String kLicenseUrl{"https://www.gnu.org/licenses/gpl-3.0.html"};

// Voluntary support (bank transfer) data.
inline constexpr QLatin1String kIban{"PL 15 1050 1243 1000 0090 6374 2739"};
inline constexpr QLatin1String kBic{"INGBPLPW"};

// Useful web addresses.
inline constexpr QLatin1String kSshKeysUrl{"https://github.com/settings/keys"};
inline constexpr QLatin1String kClassicTokenUrl{
    "https://github.com/settings/tokens/new?scopes=repo,admin:public_key&description=RepoLift"};
inline constexpr QLatin1String kFineGrainedTokenUrl{
    "https://github.com/settings/personal-access-tokens/new"};

// GitHub file size limits (GitHub uses MiB although it prints "MB").
inline constexpr std::int64_t kLargeFileWarnBytes = 50LL * 1024 * 1024;
inline constexpr std::int64_t kLargeFileBlockBytes = 100LL * 1024 * 1024;

[[nodiscard]] inline QString version()
{
    return QCoreApplication::applicationVersion();
}

[[nodiscard]] inline QString userAgent()
{
    return QStringLiteral("RepoLift/%1").arg(version());
}

} // namespace rl::app
