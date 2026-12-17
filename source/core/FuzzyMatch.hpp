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

/// Lower case without accents: "Żółć" -> "zolc", "Łódź" -> "lodz". Letters without a decomposition are mapped by hand.
[[nodiscard]] inline QString fold(const QString& text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar letter : text.normalized(QString::NormalizationForm_D)) {
        if (letter.category() == QChar::Mark_NonSpacing) {
            continue;
        }
        switch (letter.unicode()) {
        case 0x0141: case 0x0142: out += QLatin1Char('l'); break;   // Ł ł
        case 0x0110: case 0x0111: out += QLatin1Char('d'); break;   // Đ đ
        case 0x00D8: case 0x00F8: out += QLatin1Char('o'); break;   // Ø ø
        default: out += letter.toCaseFolded(); break;
        }
    }
    return out;
}

/// Scores how well `query` matches `text`. Every word of the query (split at spaces) must be found, in order of its
/// letters but not necessarily next to each other; case and accents are ignored ("lodz" finds "Łódź"). A higher score is
/// a better match: a run of letters, a match at the start of a word and an earlier match score more. An empty query
/// matches everything with score 0. Returns nothing when a word is not found.
[[nodiscard]] inline std::optional<int> score(const QString& query, const QString& text)
{
    const QStringList words = query.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return 0;
    }
    const QString haystack = fold(text);
    int total = 0;
    for (const QString& word : words) {
        const QString needle = fold(word);
        qsizetype whole = haystack.indexOf(needle);
        for (qsizetype next = whole; next > 0 && haystack.at(next - 1).isLetterOrNumber();) {
            next = haystack.indexOf(needle, next + 1);   // prefer a hit at the start of a word
            if (next < 0) {
                break;
            }
            whole = next;
        }
        if (whole >= 0) {   // the word as it is: the best case
            const bool atWordStart = whole == 0 || !haystack.at(whole - 1).isLetterOrNumber();
            total += qMax(1, 100 + int(needle.size()) * 10 + (atWordStart ? 40 : 0) - int(qMin<qsizetype>(whole, 60)));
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
        total += qMax(1, points - int(qMin<qsizetype>(position, 60)));
    }
    return total;
}

} // namespace rl::fuzzy
