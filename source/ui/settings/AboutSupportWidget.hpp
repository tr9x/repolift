/*
 * RepoLift — "About / Support" content: application identity, author and voluntary support data.
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QWidget>

class QLabel;
class QPushButton;

namespace rl {

class CopyButton;

class AboutSupportWidget : public QWidget {
    Q_OBJECT
public:
    explicit AboutSupportWidget(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();

    QLabel* m_icon = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_version = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_author = nullptr;
    QLabel* m_copyright = nullptr;
    QLabel* m_licenseNotice = nullptr;
    QLabel* m_stack = nullptr;

    QLabel* m_supportTitle = nullptr;
    QLabel* m_supportNote = nullptr;
    QLabel* m_ibanLabel = nullptr;
    QLabel* m_ibanValue = nullptr;
    QLabel* m_bicLabel = nullptr;
    QLabel* m_bicValue = nullptr;
    CopyButton* m_copyIban = nullptr;
    CopyButton* m_copyBic = nullptr;
    QLabel* m_thanks = nullptr;
    QPushButton* m_aboutQt = nullptr;
};

} // namespace rl
