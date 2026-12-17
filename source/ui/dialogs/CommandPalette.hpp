/*
 * RepoLift — the command palette (Ctrl+K): type a few letters, press Enter. Pages, actions and recent projects in
 * one list, reachable without the mouse.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QDialog>
#include <QIcon>
#include <QList>
#include <QString>

#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;

namespace rl {

struct PaletteEntry {
    QString title;
    QString detail;     ///< second line: where it leads, or a key hint
    QString group;      ///< "Go to", "Actions", "Recent projects" (already translated)
    QIcon icon;
    QString keywords;   ///< extra words that find the entry but are not shown
    std::function<void()> run;
};

class CommandPalette : public QDialog {
    Q_OBJECT
public:
    explicit CommandPalette(QWidget* parent = nullptr);

    /// Replaces the entries (call before `open()`); the search box starts empty.
    void setEntries(QList<PaletteEntry> entries);
    [[nodiscard]] int visibleCount() const;
    [[nodiscard]] QString currentTitle() const;
    void setQuery(const QString& text);

    /// Shows the palette centred in the upper part of the parent window.
    void popup();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void refill();
    void activateCurrent();
    void retranslateUi();

    QList<PaletteEntry> m_entries;
    QLineEdit* m_search = nullptr;
    QListWidget* m_list = nullptr;
    QLabel* m_empty = nullptr;
    QLabel* m_hint = nullptr;
};

} // namespace rl
