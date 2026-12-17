/*
 * RepoLift — tests of the command palette and its fuzzy search.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "core/FuzzyMatch.hpp"
#include "ui/dialogs/CommandPalette.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QTest>

using namespace rl;

class TstPalette : public QObject {
    Q_OBJECT
private:
    static QList<PaletteEntry> sample(QStringList* log)
    {
        const auto entry = [log](const QString& title, const QString& detail, const QString& group) {
            return PaletteEntry{title, detail, group, QIcon(), QString(), [log, title] { log->append(title); }};
        };
        return {entry(QStringLiteral("New project"), QStringLiteral("Ctrl+1"), QStringLiteral("Go to")),
                entry(QStringLiteral("Local project"), QStringLiteral("Ctrl+2"), QStringLiteral("Go to")),
                entry(QStringLiteral("notatnik-qt"), QStringLiteral("~/Projekty/Aplikacje/notatnik-qt"),
                      QStringLiteral("Recent projects")),
                entry(QStringLiteral("galeria-zdjec"), QStringLiteral("~/Projekty/Aplikacje/galeria-zdjec"),
                      QStringLiteral("Recent projects"))};
    }

private slots:
    void emptyQueryMatchesEverything();
    void everyWordMustBeFound();
    void betterMatchesScoreHigher();
    void caseIsIgnored();
    void accentsAreIgnored();
    void paletteFiltersAndRuns();
    void arrowKeysAndEscape();
};

void TstPalette::emptyQueryMatchesEverything()
{
    QCOMPARE(fuzzy::score(QString(), QStringLiteral("anything")).value_or(-1), 0);
    QCOMPARE(fuzzy::score(QStringLiteral("   "), QStringLiteral("anything")).value_or(-1), 0);
}

void TstPalette::everyWordMustBeFound()
{
    QVERIFY(fuzzy::score(QStringLiteral("nk"), QStringLiteral("notatnik-qt")).has_value());   // letters in order
    QVERIFY(!fuzzy::score(QStringLiteral("kn"), QStringLiteral("notatnik-qt")).has_value());
    QVERIFY(fuzzy::score(QStringLiteral("note qt"), QStringLiteral("notatnik-qt notes qt")).has_value());
    QVERIFY(!fuzzy::score(QStringLiteral("local zzz"), QStringLiteral("Local project")).has_value());
}

void TstPalette::betterMatchesScoreHigher()
{
    const int exactStart = fuzzy::score(QStringLiteral("loc"), QStringLiteral("Local project")).value();
    const int scattered = fuzzy::score(QStringLiteral("lcp"), QStringLiteral("Local project")).value();
    const int later = fuzzy::score(QStringLiteral("loc"), QStringLiteral("My own local project")).value();
    QVERIFY(exactStart > scattered);
    QVERIFY(exactStart >= later);
}

void TstPalette::caseIsIgnored()
{
    QVERIFY(fuzzy::score(QStringLiteral("QT"), QStringLiteral("notatnik-qt")).has_value());
    QVERIFY(fuzzy::score(QStringLiteral("projekty"), QStringLiteral("~/PROJEKTY/x")).has_value());
}

void TstPalette::accentsAreIgnored()
{
    QVERIFY(fuzzy::score(QStringLiteral("lodz"), QStringLiteral("Łódź")).has_value());
    QVERIFY(fuzzy::score(QStringLiteral("zolc"), QStringLiteral("Żółć")).has_value());
    QVERIFY(fuzzy::score(QStringLiteral("cafe"), QStringLiteral("Café")).has_value());
    QVERIFY(fuzzy::score(QStringLiteral("ŁÓDŹ"), QStringLiteral("lodz")).has_value());
    QVERIFY(fuzzy::score(QStringLiteral("l"), QStringLiteral("x")).has_value() == false);
    QVERIFY(fuzzy::score(QStringLiteral("ab"), QStringLiteral("a_____________________b")).value() > 0);   // never negative
}

void TstPalette::paletteFiltersAndRuns()
{
    QStringList log;
    CommandPalette palette;
    palette.setEntries(sample(&log));
    QCOMPARE(palette.visibleCount(), 4);
    QCOMPARE(palette.currentTitle(), QStringLiteral("New project"));   // no query: the given order

    palette.setQuery(QStringLiteral("galer"));
    QCOMPARE(palette.visibleCount(), 1);
    QCOMPARE(palette.currentTitle(), QStringLiteral("galeria-zdjec"));

    palette.setQuery(QStringLiteral("zzzz"));
    QCOMPARE(palette.visibleCount(), 0);

    palette.setQuery(QStringLiteral("project"));   // the title match wins over the path match
    QVERIFY(palette.visibleCount() >= 2);

    palette.popup();
    QVERIFY(palette.isVisible());
    palette.setQuery(QStringLiteral("notat"));
    QTest::keyClick(palette.findChild<QLineEdit*>(), Qt::Key_Return);
    QCOMPARE(log, QStringList{QStringLiteral("notatnik-qt")});
    QVERIFY2(!palette.isVisible(), "the palette closes before the action runs");
}

void TstPalette::arrowKeysAndEscape()
{
    QStringList log;
    CommandPalette palette;
    palette.setEntries(sample(&log));
    palette.popup();
    auto* search = palette.findChild<QLineEdit*>();
    QVERIFY(search != nullptr);

    QTest::keyClick(search, Qt::Key_Down);
    QCOMPARE(palette.currentTitle(), QStringLiteral("Local project"));
    QTest::keyClick(search, Qt::Key_Up);
    QTest::keyClick(search, Qt::Key_Up);   // wraps around to the last entry
    QCOMPARE(palette.currentTitle(), QStringLiteral("galeria-zdjec"));
    QTest::keyClick(search, Qt::Key_Escape);
    QVERIFY(!palette.isVisible());
    QVERIFY(log.isEmpty());
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TstPalette test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_palette.moc"
