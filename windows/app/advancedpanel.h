#pragma once

#include "claudeconnect.h"

#include <QFrame>
#include <QString>
#include <QThreadPool>
#include <optional>

class AppModel;
class EditField;
class QLabel;
class QPlainTextEdit;
class QPushButton;

// AdvancedPanel.swift, owner only: non-modal like the preflight panel, so the show keys keep working while it is open.
class AdvancedPanel : public QFrame
{
public:
    // Right side of `parent`, between `above` and `below`, while the model's Advanced view is open. keys: the widget
    // that takes the show keys back from the count field.
    AdvancedPanel(AppModel *model, QWidget *keys, QWidget *above, QWidget *below, QWidget *parent);
    // Waits for a copy still running.
    ~AdvancedPanel() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void place();
    void refreshStress();
    void startStress();
    void copyLogs();
    void copied(const std::optional<QString> &folder);

    AppModel *m_model;
    QWidget *m_keys;
    QWidget *m_above;
    QWidget *m_below;
    ClaudeConnect m_claude;

    QLabel *m_tag = nullptr;
    QLabel *m_version = nullptr;
    QPushButton *m_close = nullptr;
    QLabel *m_outputLabel = nullptr;
    QLabel *m_output = nullptr;
    QLabel *m_rateLabel = nullptr;
    QLabel *m_rate = nullptr;
    QLabel *m_memoryLabel = nullptr;
    QLabel *m_memory = nullptr;
    QLabel *m_timingsHeading = nullptr;
    QLabel *m_timings = nullptr;
    QLabel *m_timingValues = nullptr;
    QLabel *m_stressHeading = nullptr;
    EditField *m_count = nullptr;
    QLabel *m_switches = nullptr;
    QPushButton *m_stressButton = nullptr;
    QLabel *m_progress = nullptr;
    QLabel *m_stressState = nullptr;
    QLabel *m_stressStats = nullptr;
    QPushButton *m_cheatSheet = nullptr;
    QPushButton *m_keyMap = nullptr;
    QPushButton *m_copyLogs = nullptr;
    QLabel *m_copied = nullptr;
    QLabel *m_updatesHeading = nullptr;
    QPushButton *m_checkUpdates = nullptr;
    QLabel *m_updateLine = nullptr;
    QLabel *m_claudeLabel = nullptr;
    QLabel *m_command = nullptr;
    QPushButton *m_copyCommand = nullptr;
    QLabel *m_claudeNote = nullptr;
    QLabel *m_logHeading = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QString m_logShown;

    // The zip, the copied folder when zipping failed, or empty when copying failed; nullopt before the first click.
    std::optional<QString> m_copyResult;
    bool m_copying = false;
    // Off the GUI thread: a slow or stuck disk never holds the keys.
    QThreadPool m_copier;
};
