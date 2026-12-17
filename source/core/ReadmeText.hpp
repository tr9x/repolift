/*
 * RepoLift — the README of a project: finding it, checking it, copying a chosen file into the project and
 * taking a short plain-text description out of it.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QString>

namespace rl::readme {

/// GitHub stops rendering a README at 500 KiB, so a bigger file is not accepted as the README of a project.
inline constexpr qint64 kMaxBytes = 500 * 1024;

/// Why a file cannot (or should not) be used as the README of a project.
enum class Problem {
    None,
    Missing,      ///< the file does not exist
    NotAFile,     ///< a folder, a device ...
    Unreadable,   ///< no permission or an I/O error
    TooLarge,     ///< over kMaxBytes: GitHub shows only the beginning of it
    NotText,      ///< binary data (NUL bytes: images, PDF files, UTF-16 text ...)
    NotUtf8,      ///< text in an old code page: Polish letters would look broken on GitHub
    Empty         ///< nothing but white space
};

/// What a look into a README file found out.
struct Inspection {
    Problem problem = Problem::None;
    QString summary;   ///< first paragraph as plain text; empty when there is none
};

/// Blocking: name (not the path) of the best README in the top level of `folder` - README.md, other Markdown,
/// reStructuredText, plain text, "README" ... - or an empty string when there is none. The letter case of the
/// name does not matter ("readme.md" counts).
[[nodiscard]] QString findInFolder(const QString& folder);

/// Blocking: looks at the size and the content of the file.
[[nodiscard]] Problem check(const QString& path);

/// Blocking: check() plus summary() of the beginning of the file. The summary is only filled in when the
/// file can be read as UTF-8 text.
[[nodiscard]] Inspection inspect(const QString& path, int maxLength, const QString& projectName = {});

/// Name the file gets inside the project: README.md, README.rst, README.txt ... GitHub chooses the renderer by
/// the extension, so the extension of the chosen file is kept when GitHub understands it; anything else
/// (".md", ".markdown", no extension ...) becomes README.md.
[[nodiscard]] QString targetName(const QString& sourcePath);

/// Blocking: copies the file byte for byte, atomically (a temporary file is renamed at the end). On failure it
/// returns false and puts the reason into `error`.
[[nodiscard]] bool copyFile(const QString& sourcePath, const QString& targetPath, QString* error);

/// First real paragraph of a README as plain text, at most `maxLength` characters.
///
/// Titles, badges, images, HTML wrappers, tables, lists, code, front matter and link definitions are skipped;
/// Markdown and reStructuredText markup is removed (links keep their text). A paragraph that only repeats the
/// project name is skipped too. Longer text is cut after a sentence, or at a word with an ellipsis.
/// Returns an empty string when the README has no such paragraph.
[[nodiscard]] QString summary(const QString& text, int maxLength, const QString& projectName = {});

} // namespace rl::readme
