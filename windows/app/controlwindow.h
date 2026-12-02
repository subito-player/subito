#pragma once

#include "appmodel.h"
#include "engine/compositor.h"

#include <QPixmap>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

class AdvancedPanel;
class CueListView;
class DisplayWatcher;
class EditorPanel;
class Engine;
class KeyButton;
class KeysPanel;
class OutputWindow;
class PictureButton;
class PreflightPanel;
class PreviewWidget;
class QGridLayout;
class ProgressView;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QSlider;
class QWidget;

// Layout A: top bar, cue list or the editor, LIVE and NEXT, progress, both button rows, status line.
class ControlWindow : public QWidget
{
    Q_OBJECT

public:
    // Exists, marked for a second launch, before the engine starts; the previews stay black until attachEngine.
    ControlWindow(AppModel *model, DisplayWatcher *watcher, QWidget *parent = nullptr);

    // Never called when graphics failed: nothing then reaches a projector.
    void attachEngine(Engine *engine, OutputWindow *output);

    // Fills the control screen and takes the keys.
    void start();
    // Back on the control screen after a display change.
    void place();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    // Tab is a key like any other here, never a focus move.
    bool focusNextPrevChild(bool next) override;

private:
    QWidget *buildTopBar();
    QWidget *buildList();
    QWidget *buildPreviews();
    QWidget *buildButtons();
    QWidget *buildStatusLine();
    void refresh();
    void refreshTopBar(const Texts &s);
    void refreshBanner(const Texts &s);
    void refreshPreviews(const Texts &s);
    void refreshButtons(const Texts &s);
    void refreshStatus(const Texts &s);
    void refreshChips(const Texts &s);
    void languageChanged();
    void chooseShow();
    // The file pickers are the only modal windows: rehearsal, or editing where allowed; the banner says so.
    QStringList pickFiles(bool rehearsalOnly, const std::function<QStringList()> &dialog);
    void tick();
    std::optional<Compositor::Layer> nextLayer() const;

    AppModel *m_model;
    Engine *m_engine = nullptr;
    OutputWindow *m_output = nullptr;
    DisplayWatcher *m_watcher;
    QTimer m_tick;
    QString m_coveredBy;
    bool m_picking = false;

    QPushButton *m_rehearsal = nullptr;
    QPushButton *m_concert = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_projector = nullptr;
    QLabel *m_audio = nullptr;
    QLabel *m_lastKey = nullptr;
    QPushButton *m_hungarian = nullptr;
    QPushButton *m_english = nullptr;
    QLabel *m_modeBanner = nullptr;
    QLabel *m_banner = nullptr;
    QPushButton *m_open = nullptr;
    QWidget *m_listHeader = nullptr;
    QScrollArea *m_scroll = nullptr;
    CueListView *m_list = nullptr;
    EditorPanel *m_editorPanel = nullptr;
    QLabel *m_liveLabel = nullptr;
    QLabel *m_nextLabel = nullptr;
    QLabel *m_liveBrief = nullptr;
    QLabel *m_nextBrief = nullptr;
    QGridLayout *m_previews = nullptr;
    QLabel *m_liveBlack = nullptr;
    QLabel *m_nextBlack = nullptr;
    PreviewWidget *m_livePreview = nullptr;
    PreviewWidget *m_nextPreview = nullptr;
    QSlider *m_scrub = nullptr;
    // Only while the park slider is dragged; released, it becomes parkArmedAt.
    std::optional<double> m_scrubAt;
    ProgressView *m_progress = nullptr;
    KeyButton *m_go = nullptr;
    std::vector<std::pair<KeyButton *, Command>> m_transport;
    QLabel *m_picturesHeading = nullptr;
    std::vector<PictureButton *> m_pictures;
    std::map<QString, QPixmap> m_thumbnails;
    QLabel *m_status = nullptr;
    QHBoxLayout *m_chips = nullptr;
    QString m_chipsShown;
    std::pair<std::optional<int>, std::optional<int>> m_revealed;
    std::optional<int> m_nextBreakIndex;
    std::optional<Compositor::Layer> m_nextBreak;
    PreflightPanel *m_preflight = nullptr;
    // --- W6 ---
    QPushButton *m_updateBadge = nullptr;
    QPushButton *m_keysButton = nullptr;
    KeysPanel *m_keysPanel = nullptr;
    AdvancedPanel *m_advancedPanel = nullptr;
};
