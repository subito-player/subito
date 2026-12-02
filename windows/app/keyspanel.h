#pragma once

#include <QFrame>
#include <QString>

class AppModel;
class QLabel;
class QPushButton;
class QVBoxLayout;

// KeysPanel.swift: the ? list. Non-modal and never focusable, so Enter, Space and the arrows keep reaching the show.
class KeysPanel : public QFrame
{
public:
    // Top left of `parent`, just below `above`; hidden until the ? button.
    KeysPanel(AppModel *model, QWidget *above, QWidget *parent);

    void toggle();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void place();

    AppModel *m_model;
    QWidget *m_above;
    QWidget *m_header = nullptr;
    QWidget *m_content = nullptr;
    QLabel *m_title = nullptr;
    QPushButton *m_close = nullptr;
    QVBoxLayout *m_rows = nullptr;
    QString m_shown;
};
