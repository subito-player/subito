#pragma once

#include "strings.h"

#include <QFrame>
#include <QString>
#include <QThreadPool>
#include <optional>
#include <set>
#include <vector>

class AppModel;
class QCheckBox;
class QLabel;
class QPushButton;
class QVBoxLayout;

// PreflightPanel.swift: non-modal, so the show keys and the rest of the window keep working while it is open.
class PreflightPanel : public QFrame
{
    Q_OBJECT

public:
    // Sits on `parent` just above `statusLine`, hidden until the status line is clicked.
    PreflightPanel(AppModel *model, QWidget *statusLine, QWidget *parent);
    // Waits for a copy still running.
    ~PreflightPanel() override;

    void toggle();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void place();
    void copyLogs();
    void copied(const std::optional<QString> &folder);
    QWidget *row(const QString &dot, const QString &heading, const QString &title, const QString &detail);

    AppModel *m_model;
    QWidget *m_statusLine;
    QWidget *m_header = nullptr;
    QWidget *m_content = nullptr;
    QLabel *m_title = nullptr;
    QPushButton *m_close = nullptr;
    QVBoxLayout *m_rows = nullptr;
    std::vector<std::pair<QCheckBox *, Texts::ManualCheck>> m_ticks;
    QPushButton *m_copy = nullptr;
    QLabel *m_copied = nullptr;
    // The copied folder, or empty when copying failed; nullopt before the first click.
    std::optional<QString> m_copyResult;
    bool m_copying = false;
    // Off the GUI thread: a slow or stuck disk never holds the keys.
    QThreadPool m_copier;
    QString m_shown;
};
