/*
 * RepoLift — "About" dialog (wraps the About / Support content).
 * Author: Z3r[0x30]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QDialog>

class QPushButton;

namespace rl {

class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

private:
    void retranslateUi();

    QPushButton* m_close = nullptr;
};

} // namespace rl
