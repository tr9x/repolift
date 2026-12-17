/*
 * RepoLift — README helpers implementation.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "core/ReadmeText.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringConverter>
#include <QStringList>
#include <QStringView>

#include <algorithm>
#include <array>

namespace rl::readme {

namespace {

/// Enough to find the first paragraph of any README.
constexpr qint64 kHeadBytes = 64 * 1024;

/// ASCII punctuation that must survive the markup clean-up (escaped characters, code) is parked in the
/// private use area of Unicode and brought back at the end.
constexpr char16_t kParkBase = 0xE000;

QRegularExpression makeRegex(const QString& pattern, QRegularExpression::PatternOptions options = {})
{
    return QRegularExpression(pattern, options | QRegularExpression::UseUnicodePropertiesOption);
}

/// Calls `replacement(match)` for every match and puts the returned text in its place.
template <typename Replacement>
QString replaceWith(const QString& text, const QRegularExpression& expression, Replacement&& replacement)
{
    QString out;
    out.reserve(text.size());
    qsizetype last = 0;
    QRegularExpressionMatchIterator iterator = expression.globalMatch(text);
    while (iterator.hasNext()) {
        const QRegularExpressionMatch match = iterator.next();
        out.append(QStringView(text).mid(last, match.capturedStart() - last));
        out.append(replacement(match));
        last = match.capturedEnd();
    }
    out.append(QStringView(text).mid(last));
    return out;
}

// --- finding and checking the file ---------------------------------------------------------------------------------

/// Lower rank = better README.
int rank(const QString& lowerName)
{
    static const QStringList markdown{QStringLiteral("readme.markdown"), QStringLiteral("readme.mdown"),
                                      QStringLiteral("readme.mkd")};
    static const QStringList markup{QStringLiteral("readme.adoc"), QStringLiteral("readme.asciidoc"),
                                    QStringLiteral("readme.org"), QStringLiteral("readme.textile")};
    if (lowerName == QLatin1String("readme.md")) {
        return 0;
    }
    if (markdown.contains(lowerName)) {
        return 1;
    }
    if (lowerName == QLatin1String("readme.rst")) {
        return 2;
    }
    if (markup.contains(lowerName)) {
        return 3;
    }
    if (lowerName == QLatin1String("readme.txt")) {
        return 4;
    }
    if (lowerName == QLatin1String("readme")) {
        return 5;
    }
    return 6;
}

QString decodeUtf8(const QByteArray& bytes, bool* ok)
{
    QStringDecoder decoder(QStringConverter::Utf8);
    const QString text = decoder(bytes);
    *ok = !decoder.hasError();
    return text;
}

/// A head cut out of a longer file may end in the middle of a multi-byte character: drop the broken tail.
void trimIncompleteUtf8Tail(QByteArray* bytes)
{
    qsizetype index = bytes->size() - 1;
    int continuation = 0;
    while (index >= 0 && continuation < 3 && (static_cast<unsigned char>(bytes->at(index)) & 0xC0) == 0x80) {
        --index;
        ++continuation;
    }
    if (index < 0) {
        return;
    }
    const auto lead = static_cast<unsigned char>(bytes->at(index));
    int needed = 0;
    if (lead >= 0xF0) {
        needed = 3;
    } else if (lead >= 0xE0) {
        needed = 2;
    } else if (lead >= 0xC0) {
        needed = 1;
    }
    if (needed > continuation) {
        bytes->truncate(index);
    }
}

// --- from README text to a description -------------------------------------------------------------------------------

QString park(const QString& text)
{
    QString out = text;
    for (QChar& ch : out) {
        const char16_t code = ch.unicode();
        if (code > 0x20 && code < 0x7F && !ch.isLetterOrNumber()) {
            ch = QChar(static_cast<char16_t>(kParkBase + code));
        }
    }
    return out;
}

QString unpark(const QString& text)
{
    QString out = text;
    for (QChar& ch : out) {
        const char16_t code = ch.unicode();
        if (code >= kParkBase && code < kParkBase + 0x80) {
            ch = QChar(static_cast<char16_t>(code - kParkBase));
        }
    }
    return out;
}

/// "&amp;" -> "&", "&#8212;" -> "—"; unknown entities stay as they are.
QString decodeEntities(const QString& text)
{
    struct Named {
        QLatin1String name;
        char32_t codePoint;
    };
    static constexpr std::array<Named, 22> kNamed{{{QLatin1String("amp"), U'&'},     {QLatin1String("lt"), U'<'},
                                                   {QLatin1String("gt"), U'>'},      {QLatin1String("quot"), U'"'},
                                                   {QLatin1String("apos"), U'\''},   {QLatin1String("nbsp"), U' '},
                                                   {QLatin1String("copy"), 0x00A9},  {QLatin1String("reg"), 0x00AE},
                                                   {QLatin1String("trade"), 0x2122}, {QLatin1String("mdash"), 0x2014},
                                                   {QLatin1String("ndash"), 0x2013}, {QLatin1String("hellip"), 0x2026},
                                                   {QLatin1String("laquo"), 0x00AB}, {QLatin1String("raquo"), 0x00BB},
                                                   {QLatin1String("middot"), 0x00B7}, {QLatin1String("bull"), 0x2022},
                                                   {QLatin1String("rarr"), 0x2192},  {QLatin1String("larr"), 0x2190},
                                                   {QLatin1String("harr"), 0x2194},  {QLatin1String("times"), 0x00D7},
                                                   {QLatin1String("deg"), 0x00B0},   {QLatin1String("euro"), 0x20AC}}};
    static const QRegularExpression entity = makeRegex(QStringLiteral(R"(&(#[0-9]{1,7}|#[xX][0-9A-Fa-f]{1,6}|[A-Za-z][A-Za-z0-9]{1,8});)"));

    return replaceWith(text, entity, [](const QRegularExpressionMatch& match) -> QString {
        const QString body = match.captured(1);
        if (body.startsWith(QLatin1Char('#'))) {
            const bool hex = body.size() > 1 && (body.at(1) == QLatin1Char('x') || body.at(1) == QLatin1Char('X'));
            bool ok = false;
            const uint code = body.mid(hex ? 2 : 1).toUInt(&ok, hex ? 16 : 10);
            if (ok && code > 0 && code <= 0x10FFFF && !(code >= 0xD800 && code <= 0xDFFF)) {
                const char32_t codePoint = code;
                return QString::fromUcs4(&codePoint, 1);
            }
            return match.captured(0);
        }
        for (const Named& named : kNamed) {
            if (body == named.name) {
                const char32_t codePoint = named.codePoint;
                return QString::fromUcs4(&codePoint, 1);
            }
        }
        return match.captured(0);
    });
}

/// Removes the Markdown / reStructuredText markup of one paragraph (already joined into a single line).
QString toPlainText(QString text)
{
    // reStructuredText first: roles and links use backticks too.
    static const QRegularExpression rstRole = makeRegex(QStringLiteral(R"(:[A-Za-z][\w.+-]*:`([^`]+)`)"));
    static const QRegularExpression rstTargetLink = makeRegex(QStringLiteral(R"(`([^`<]+?)\s*<[^>`]+>`_{1,2})"));
    static const QRegularExpression rstNamedLink = makeRegex(QStringLiteral(R"(`([^`]+)`_{1,2}(?!\w))"));
    text.replace(rstRole, QStringLiteral("\\1"));
    text.replace(rstTargetLink, QStringLiteral("\\1"));
    text.replace(rstNamedLink, QStringLiteral("\\1"));

    // Code spans keep their content untouched (no emphasis inside code).
    static const QRegularExpression codeSpan = makeRegex(QStringLiteral(R"((?<!`)(`+)(?!`)(.+?)(?<!`)\1(?!`))"));
    text = replaceWith(text, codeSpan,
                       [](const QRegularExpressionMatch& match) { return park(match.captured(2)); });

    // Backslash escapes: "\*" is a plain star.
    static const QRegularExpression escape = makeRegex(QStringLiteral(R"(\\([!-/:-@\[-`{-~]))"));
    text = replaceWith(text, escape, [](const QRegularExpressionMatch& match) { return park(match.captured(1)); });

    static const QRegularExpression autolink = makeRegex(QStringLiteral(R"(<((?:https?|ftp|mailto):[^>\s]+)>)"));
    text.replace(autolink, QStringLiteral("\\1"));

    // Images vanish; a link keeps its text. Order matters: a badge is a link around an image.
    static const QRegularExpression image =
        makeRegex(QStringLiteral(R"(!\[[^\]]*\](?:\((?:[^()]|\([^()]*\))*\)|\[[^\]]*\]))"));
    static const QRegularExpression link =
        makeRegex(QStringLiteral(R"(\[([^\]]*)\](?:\((?:[^()]|\([^()]*\))*\)|\[[^\]]*\]))"));
    text.remove(image);
    text.replace(link, QStringLiteral("\\1"));

    // Emphasis. Underscores inside a word ("snake_case") and lone stars ("2 * 3") are left alone.
    static const QRegularExpression strongStar = makeRegex(QStringLiteral(R"(\*\*(?=\S)(.+?)(?<=\S)\*\*)"));
    static const QRegularExpression strongUnderscore = makeRegex(QStringLiteral(R"((?<!\w)__(?=\S)(.+?)(?<=\S)__(?!\w))"));
    static const QRegularExpression strike = makeRegex(QStringLiteral(R"(~~(?=\S)(.+?)(?<=\S)~~)"));
    static const QRegularExpression emphasisStar = makeRegex(QStringLiteral(R"((?<![\w*])\*(?=[^\s*])(.+?)(?<=[^\s*])\*(?![\w*]))"));
    static const QRegularExpression emphasisUnderscore = makeRegex(QStringLiteral(R"((?<!\w)_(?=[^\s_])(.+?)(?<=[^\s_])_(?!\w))"));
    text.replace(strongStar, QStringLiteral("\\1"));
    text.replace(strongUnderscore, QStringLiteral("\\1"));
    text.replace(strike, QStringLiteral("\\1"));
    text.replace(emphasisStar, QStringLiteral("\\1"));
    text.replace(emphasisUnderscore, QStringLiteral("\\1"));

    text = decodeEntities(text);
    return unpark(text).simplified();
}

/// Comments, HTML headings, wrappers and tags are removed before the text is cut into lines; headings turn into
/// Markdown headings so that the line scanner sees them.
QString prepareText(QString text)
{
    text.remove(QChar(0xFEFF));
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    // YAML front matter ("---", key: value ... "---") is metadata, not text.
    static const QRegularExpression frontMatter =
        makeRegex(QStringLiteral(R"(\A---[ \t]*\n[A-Za-z_][\w.-]*[ \t]*:.*?\n(?:---|\.\.\.)[ \t]*(?:\n|\z))"),
                  QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch front = frontMatter.match(text);
    if (front.hasMatch()) {
        text.remove(0, front.capturedLength());
    }

    static const QRegularExpression comment =
        makeRegex(QStringLiteral(R"(<!--.*?(?:-->|\z))"), QRegularExpression::DotMatchesEverythingOption);
    text.remove(comment);

    constexpr auto kInsensitiveDot = QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption;
    static const QRegularExpression htmlHeading =
        makeRegex(QStringLiteral(R"(<h([1-6])\b[^>]*>(.*?)</h\1\s*>)"), kInsensitiveDot);
    static const QRegularExpression anyTag = makeRegex(QStringLiteral(R"(<[^>]*>)"));
    text = replaceWith(text, htmlHeading, [](const QRegularExpressionMatch& match) {
        QString inner = match.captured(2);
        inner.remove(anyTag);
        return QStringLiteral("\n\n") + QString(match.captured(1).toInt(), QLatin1Char('#')) + QLatin1Char(' ')
               + inner.simplified() + QStringLiteral("\n\n");
    });

    // Blocks whose content is never a description: code, tables, lists, scripts, folded sections ...
    static const QRegularExpression blocks = makeRegex(
        QStringLiteral(R"(<(pre|table|ul|ol|dl|script|style|details|svg|picture|video|audio|iframe)\b[^>]*>.*?</\1\s*>)"),
        kInsensitiveDot);
    text.replace(blocks, QStringLiteral("\n\n"));

    static const QRegularExpression lineBreak = makeRegex(QStringLiteral(R"(<br\s*/?>)"), QRegularExpression::CaseInsensitiveOption);
    text.replace(lineBreak, QStringLiteral(" "));

    // Only real HTML tags are removed: "vector<int>" must survive.
    static const QRegularExpression blockTag = makeRegex(
        QStringLiteral(R"(</?(?:p|div|center|section|article|header|footer|nav|main|aside|figure|figcaption|blockquote|li|dd|dt|tr|td|th|hr)(?:\s[^>]*)?/?>)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression inlineTag = makeRegex(
        QStringLiteral(R"(</?(?:a|abbr|b|big|cite|code|del|em|font|i|img|ins|kbd|mark|q|s|samp|small|source|span|strike|strong|sub|sup|tt|u|var|nobr|wbr)(?:\s[^>]*)?/?>)"),
        QRegularExpression::CaseInsensitiveOption);
    text.replace(blockTag, QStringLiteral("\n\n"));
    text.remove(inlineTag);
    return text;
}

/// "About", "Overview", "Opis", "O programie" ...: a section whose first paragraph describes the project.
bool looksLikeIntroHeading(const QString& heading)
{
    static const QStringList prefixes{
        QStringLiteral("about"),        QStringLiteral("overview"),     QStringLiteral("description"),
        QStringLiteral("introduction"), QStringLiteral("intro"),        QStringLiteral("summary"),
        QStringLiteral("what is"),      QStringLiteral("what's"),       QStringLiteral("opis"),
        QStringLiteral("o programie"),  QStringLiteral("o projekcie"),  QStringLiteral("o aplikacji"),
        QStringLiteral("wstęp"),        QStringLiteral("wstep"),        QStringLiteral("wprowadzenie"),
        QStringLiteral("czym jest"),    QStringLiteral("co to jest"),   QStringLiteral("informacje")};
    QString text = heading.toLower();
    qsizetype start = 0;
    while (start < text.size() && !text.at(start).isLetter()) {
        ++start;   // skip emoji and punctuation in front of the words
    }
    text = text.mid(start);
    for (const QString& prefix : prefixes) {
        if (text.startsWith(prefix)) {
            return true;
        }
    }
    return false;
}

/// Lower-case letters and digits only: "My-Project" and "my project" are the same name.
QString squash(const QString& text)
{
    QString out;
    for (const QChar ch : text) {
        if (ch.isLetterOrNumber()) {
            out += ch.toLower();
        }
    }
    return out;
}

bool isUseful(const QString& plain, const QString& projectName)
{
    int letters = 0;
    for (const QChar ch : plain) {
        if (ch.isLetter()) {
            ++letters;
        }
    }
    if (letters < 3) {
        return false;   // "v1.0", "***", an emoji ...
    }
    if (plain.compare(QLatin1String("[TOC]"), Qt::CaseInsensitive) == 0) {
        return false;
    }
    const bool singleWord = !plain.contains(QLatin1Char(' '));
    if (singleWord && (plain.startsWith(QLatin1String("http://")) || plain.startsWith(QLatin1String("https://"))
                       || plain.startsWith(QLatin1String("www.")))) {
        return false;   // a bare address is not a description
    }
    return projectName.isEmpty() || squash(plain) != squash(projectName);
}

/// At most `maxLength` characters: cut after a sentence when there is one in the second half, otherwise at a
/// word, with an ellipsis.
QString shorten(const QString& text, int maxLength)
{
    if (text.size() <= maxLength) {
        return text;
    }
    const qsizetype earliest = maxLength * 2 / 5;
    for (qsizetype index = maxLength - 1; index >= earliest; --index) {
        const QChar ch = text.at(index);
        if ((ch == QLatin1Char('.') || ch == QLatin1Char('!') || ch == QLatin1Char('?') || ch == QChar(0x2026))
            && text.at(index + 1).isSpace()) {
            return text.left(index + 1);
        }
    }
    QString cut = text.left(maxLength > 1 ? maxLength - 1 : 0);
    const qsizetype space = cut.lastIndexOf(QLatin1Char(' '));
    if (space >= earliest) {
        cut.truncate(space);
    }
    if (!cut.isEmpty() && cut.back().isHighSurrogate()) {
        cut.chop(1);
    }
    static const QString trailing = QStringLiteral(",;:-–—(/");
    while (!cut.isEmpty() && (cut.back().isSpace() || trailing.contains(cut.back()))) {
        cut.chop(1);
    }
    return cut + QChar(0x2026);
}

} // namespace

QString findInFolder(const QString& folder)
{
    const QStringList names = QDir(folder).entryList(QDir::Files, QDir::Name);
    QString best;
    int bestRank = 100;
    for (const QString& name : names) {
        const QString lower = name.toLower();
        if (lower != QLatin1String("readme") && !lower.startsWith(QLatin1String("readme."))) {
            continue;
        }
        const int current = rank(lower);
        if (current < bestRank) {
            best = name;
            bestRank = current;
        }
    }
    return best;
}

Problem check(const QString& path)
{
    const QFileInfo info(path);
    if (!info.exists()) {
        return Problem::Missing;
    }
    if (!info.isFile()) {
        return Problem::NotAFile;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return Problem::Unreadable;
    }
    if (file.size() > kMaxBytes) {
        return Problem::TooLarge;
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        return Problem::Unreadable;
    }
    if (data.contains('\0')) {
        return Problem::NotText;
    }
    bool valid = true;
    QString text = decodeUtf8(data, &valid);
    if (!valid) {
        return Problem::NotUtf8;
    }
    text.remove(QChar(0xFEFF));
    return text.trimmed().isEmpty() ? Problem::Empty : Problem::None;
}

Inspection inspect(const QString& path, int maxLength, const QString& projectName)
{
    Inspection result;
    result.problem = check(path);
    if (result.problem != Problem::None && result.problem != Problem::TooLarge) {
        return result;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.problem = Problem::Unreadable;
        return result;
    }
    QByteArray head = file.read(kHeadBytes);
    if (file.size() > kHeadBytes) {
        trimIncompleteUtf8Tail(&head);
    }
    bool valid = true;
    const QString text = decodeUtf8(head, &valid);
    if (valid) {
        result.summary = summary(text, maxLength, projectName);
    }
    return result;
}

QString targetName(const QString& sourcePath)
{
    const QString suffix = QFileInfo(sourcePath).suffix().toLower();
    static const QStringList keep{QStringLiteral("rst"),     QStringLiteral("txt"),       QStringLiteral("org"),
                                  QStringLiteral("textile"), QStringLiteral("rdoc"),      QStringLiteral("creole"),
                                  QStringLiteral("mediawiki"), QStringLiteral("wiki"),    QStringLiteral("pod")};
    if (suffix == QLatin1String("adoc") || suffix == QLatin1String("asciidoc") || suffix == QLatin1String("asc")) {
        return QStringLiteral("README.adoc");
    }
    if (suffix == QLatin1String("text")) {
        return QStringLiteral("README.txt");
    }
    if (keep.contains(suffix)) {
        return QStringLiteral("README.") + suffix;
    }
    return QStringLiteral("README.md");
}

bool copyFile(const QString& sourcePath, const QString& targetPath, QString* error)
{
    QString scratch;
    QString& message = error != nullptr ? *error : scratch;
    const QString sourceName = QFileInfo(sourcePath).fileName();

    QFile source(sourcePath);
    if (!source.open(QIODevice::ReadOnly)) {
        message = QCoreApplication::translate("rl::readme", "Cannot read \"%1\": %2")
                      .arg(sourceName, source.errorString());
        return false;
    }
    const QByteArray data = source.read(kMaxBytes + 1);
    if (source.error() != QFileDevice::NoError) {
        message = QCoreApplication::translate("rl::readme", "Cannot read \"%1\": %2")
                      .arg(sourceName, source.errorString());
        return false;
    }
    if (data.size() > kMaxBytes) {
        message = QCoreApplication::translate("rl::readme", "\"%1\" is larger than 500 KB.").arg(sourceName);
        return false;
    }

    QSaveFile target(targetPath);
    if (!target.open(QIODevice::WriteOnly)) {
        message = target.errorString();
        return false;
    }
    if (target.write(data) != data.size()) {
        message = target.errorString();
        target.cancelWriting();
        return false;
    }
    if (!target.commit()) {
        message = target.errorString();
        return false;
    }
    return true;
}

QString summary(const QString& text, int maxLength, const QString& projectName)
{
    if (maxLength < 1) {
        return {};
    }

    static const QRegularExpression quotePrefix = makeRegex(QStringLiteral(R"(^[ \t]{0,3}(?:>[ \t]?)+)"));
    static const QRegularExpression fenceStart = makeRegex(QStringLiteral(R"(^ {0,3}(`{3,}|~{3,}))"));
    static const QRegularExpression atxHeading = makeRegex(QStringLiteral(R"(^ {0,3}(#{1,6})(?:[ \t]+(.*?))?[ \t]*$)"));
    static const QRegularExpression adornment = makeRegex(QStringLiteral(R"RE(^ {0,3}([=\-~^"'`#*+_.:<>])\1{2,}[ \t]*$)RE"));
    static const QRegularExpression tableRow = makeRegex(QStringLiteral(R"(^\s*\|)"));
    static const QRegularExpression tableDelimiter =
        makeRegex(QStringLiteral(R"(^\s*\|?\s*:?-{2,}:?\s*(?:\|\s*:?-{2,}:?\s*)+\|?\s*$)"));
    static const QRegularExpression linkDefinition = makeRegex(QStringLiteral(R"(^ {0,3}\[[^\]]+\]:[ \t]+\S+)"));
    static const QRegularExpression directive = makeRegex(QStringLiteral(R"(^\.\.(?:[ \t]|$))"));
    static const QRegularExpression fieldList = makeRegex(QStringLiteral(R"(^:[^:\s][^:]*:(?:[ \t]|$))"));
    static const QRegularExpression listItem = makeRegex(QStringLiteral(R"(^ {0,3}(?:[-*+]|\d{1,9}[.)])(?:[ \t]+|$))"));
    static const QRegularExpression alert = makeRegex(QStringLiteral(R"(^\[![A-Za-z]+\][ \t]*$)"));

    const QStringList lines = prepareText(text).split(QLatin1Char('\n'));

    QStringList paragraph;          // lines of the paragraph being collected
    bool inFence = false;
    QChar fenceChar;
    qsizetype fenceLength = 0;
    bool skipIndented = false;      // inside a list item, a directive or a field list
    bool inAlert = false;           // inside a GitHub alert ("> [!NOTE]" ...): a note, not the description
    bool sectionAllowed = true;     // false below headings that are not about the project itself
    int headings = 0;
    QString found;

    // The markup clean-up is quadratic on a pathological paragraph, so only the beginning of one is processed:
    // far more than the description can hold, even when it is full of long link addresses.
    const qsizetype rawLimit = std::max<qsizetype>(2000, static_cast<qsizetype>(maxLength) * 40);
    const auto takeParagraph = [&]() {
        QString raw = paragraph.join(QLatin1Char(' '));
        paragraph.clear();
        if (raw.size() > rawLimit) {
            raw.truncate(rawLimit);
        }
        return toPlainText(raw);
    };
    const auto onHeading = [&](int level, const QString& title) {
        ++headings;
        sectionAllowed = headings == 1 ? (level <= 1 || looksLikeIntroHeading(title)) : looksLikeIntroHeading(title);
    };
    // Ends the paragraph; true when it is the description we are looking for.
    const auto flush = [&]() -> bool {
        if (paragraph.isEmpty()) {
            return false;
        }
        const QString plain = takeParagraph();
        if (!sectionAllowed || !isUseful(plain, projectName)) {
            return false;
        }
        found = plain;
        return true;
    };

    for (const QString& rawLine : lines) {
        QString line = rawLine;

        if (inFence) {
            const QString closing = line.trimmed();
            if (closing.size() >= fenceLength && closing.count(fenceChar) == closing.size()) {
                inFence = false;
            }
            continue;
        }

        const QRegularExpressionMatch quote = quotePrefix.match(line);
        if (inAlert) {
            if (quote.hasMatch()) {
                continue;
            }
            inAlert = false;
        }
        if (quote.hasMatch()) {
            line = line.mid(quote.capturedLength());
        }
        if (line.endsWith(QLatin1Char('\\')) && !line.endsWith(QLatin1String("\\\\"))) {
            line.chop(1);   // a backslash at the end of a line is a hard line break
        }

        if (line.trimmed().isEmpty()) {
            if (flush()) {
                break;
            }
            continue;
        }

        const int indent = [&line] {
            int width = 0;
            for (const QChar ch : line) {
                if (ch == QLatin1Char(' ')) {
                    ++width;
                } else if (ch == QLatin1Char('\t')) {
                    width += 4;
                } else {
                    break;
                }
            }
            return width;
        }();

        if (skipIndented) {
            if (indent >= 1) {
                continue;
            }
            skipIndented = false;
        }
        if (indent >= 4 && paragraph.isEmpty()) {
            continue;   // indented code block
        }

        const QRegularExpressionMatch fence = fenceStart.match(line);
        if (fence.hasMatch() && (fence.captured(1).at(0) == QLatin1Char('`') || paragraph.isEmpty())) {
            if (flush()) {
                break;
            }
            inFence = true;
            fenceChar = fence.captured(1).at(0);
            fenceLength = fence.captured(1).size();
            continue;
        }

        const QRegularExpressionMatch heading = atxHeading.match(line);
        if (heading.hasMatch()) {
            if (flush()) {
                break;
            }
            QString title = heading.captured(2);
            while (title.endsWith(QLatin1Char('#'))) {
                title.chop(1);
            }
            onHeading(static_cast<int>(heading.captured(1).size()), title.trimmed());
            continue;
        }

        const QRegularExpressionMatch rule = adornment.match(line);
        if (rule.hasMatch()) {
            if (!paragraph.isEmpty()) {
                // The collected line was a title (Markdown "===" / "---", reStructuredText adornments).
                const QString title = takeParagraph();
                onHeading(rule.captured(1) == QLatin1String("-") ? 2 : 1, title);
            }
            continue;
        }

        if (tableRow.match(line).hasMatch() || tableDelimiter.match(line).hasMatch()) {
            if (flush()) {
                break;
            }
            continue;
        }
        if (directive.match(line).hasMatch() || fieldList.match(line).hasMatch() || listItem.match(line).hasMatch()) {
            if (flush()) {
                break;
            }
            skipIndented = true;
            continue;
        }
        if (alert.match(line.trimmed()).hasMatch()) {
            if (flush()) {
                break;
            }
            inAlert = quote.hasMatch();
            continue;
        }
        if (linkDefinition.match(line).hasMatch()) {
            continue;
        }

        paragraph << line.trimmed();
    }
    if (found.isEmpty() && !flush()) {
        return {};
    }
    return shorten(found.simplified(), maxLength);
}

} // namespace rl::readme
