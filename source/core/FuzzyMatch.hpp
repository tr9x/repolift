/*
 * RepoLift — forgiving text search for the command palette ("nk" finds "notatnik-qt").
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace rl::fuzzy {

/// Scores how well `query` matches `text`. Every word of the query (split at spaces) must be found, in order of its
/// letters but not necessarily next to each other; case and accents of the base letter are ignored. A higher score is
/// a better match: a run of letters, a match at the start of a word and an earlier match score more. An empty query
/// matches everything with score 0. Returns nothing when a word is not found.
[[nodiscard]] inline std::optional<int> score(const QString& query, const QString& text)
{
    const QStringList words = query.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return 0;
    }
    const QString haystack = text.toCaseFolded();
    int total = 0;
    for (const QString& word : words) {
        const QString needle = word.toCaseFolded();
        const qsizetype whole = haystack.indexOf(needle);
        if (whole >= 0) {   // the word as it is: the best case
            const bool atWordStart = whole == 0 || !haystack.at(whole - 1).isLetterOrNumber();
            total += 100 + int(needle.size()) * 10 + (atWordStart ? 40 : 0) - int(qMin<qsizetype>(whole, 60));
            continue;
        }
        qsizetype position = 0;
        int run = 0;
        int points = 0;
        for (const QChar letter : needle) {
            const qsizetype found = haystack.indexOf(letter, position);
            if (found < 0) {
                return std::nullopt;
            }
            run = found == position && position > 0 ? run + 1 : 0;
            const bool atWordStart = found == 0 || !haystack.at(found - 1).isLetterOrNumber();
            points += 10 + run * 5 + (atWordStart ? 15 : 0);
            position = found + 1;
        }
        total += points - int(qMin<qsizetype>(position, 60));
    }
    return total;
}

} // namespace rl::fuzzy
