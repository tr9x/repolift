/*
 * RepoLift — the "selected project" strip at the top of the project pages: what the folder is called, where it is and a
 * few facts about it (type, number of files, size, README, result of the check) in one place.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QFrame>
#include <QList>
#include <QString>
#include <QStringList>

class QLabel;
class QLayout;
class QPushButton;

namespace rl {

class ElidedLabel;

class ProjectStrip : public QFrame {
    Q_OBJECT
public:
    /// A small status pill under the path.
    struct Chip {
        QString text;
        QString toolTip;
        const char* kind = "neutral";   ///< neutral, info, success, warning or danger (a string literal)
    };

    explicit ProjectStrip(QWidget* parent = nullptr);

    /// Shows the folder: its name, its path (the home folder is written as "~") and a button that opens it in the file
    /// manager. The chips stay as they are until setChips() is called.
    void setFolder(const QString& folder);
    /// Nothing is chosen: a calm dashed row with the text given to setEmptyText() and a "Choose folder…" button.
    void clearFolder();
    /// The words of the empty state (they depend on the page, so the page translates them).
    void setEmptyText(const QString& title, const QString& hint);
    void setChips(const QList<Chip>& chips);
    /// A folder is being dragged over the page: the empty state shows that this is where it will land (a strip that
    /// already shows a project leaves the highlight to the card around it, so that the content keeps its place).
    void setDragActive(bool active);

    [[nodiscard]] QString folder() const { return m_folder; }
    [[nodiscard]] bool isEmpty() const { return m_folder.isEmpty(); }
    [[nodiscard]] QStringList chipTexts() const;
    [[nodiscard]] QString nameText() const;
    [[nodiscard]] QString pathText() const;

signals:
    /// The "Choose folder…" button of the empty state was pressed.
    void chooseFolderRequested();
    /// The file manager could not be started.
    void revealFailed();

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    class Tile;

    void retranslateUi();
    void applyState();
    void onButtonClicked();
    void clearChips();

    Tile* m_tile = nullptr;
    QLabel* m_name = nullptr;
    ElidedLabel* m_path = nullptr;
    QLayout* m_chips = nullptr;
    QPushButton* m_button = nullptr;
    QString m_folder;
    QString m_emptyTitle;
    QString m_emptyHint;
    bool m_dragActive = false;
};

} // namespace rl
