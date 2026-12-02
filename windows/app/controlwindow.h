#pragma once

#include "appmodel.h"
#include "engine/compositor.h"

#include <QFont>
#include <QLabel>
#include <QPixmap>
#include <QPointer>
#include <QRect>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

class AdvancedPanel;
class BlackPreview;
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

// A label that never sets the window's minimum width: what does not fit ends in "…", rich text keeping its colours.
class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;
    std::function<void()> onClick;

    void setFullText(const QString &text);
    QString fullText() const { return m_full; }
    // What the layout plans for, whatever the text; 0 plans for the text's own width.
    void setPreferredWidth(int width);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {0, sizeHint().height()}; }

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    void measure();
    void fit();

    QString m_full;
    QSize m_natural;
    int m_preferred = 0;
};

// The control window's text rules, shared with tst_window: no text ever widens the window or overlaps another.
namespace ControlLayout {
// Left and right of a key's label.
constexpr int keyPadding = 6;
struct KeyLabel
{
    QFont font;
    // Elided only when even the smallest font is too wide.
    QString text;
};
// A transport key's label in `width` pixels: 17 px, down to 12 px on a narrow key (GO: 44 px).
KeyLabel keyLabel(const QString &label, bool go, int width);

QFont pictureNameFont();
QFont pictureKeyFont();
struct PictureLabels
{
    QRect name;
    QRect key;
};
// The name above the key: under the thumbnail when filled, the pair centred when empty.
PictureLabels pictureLabels(const QRect &inner, bool filled, int nameHeight, int keyHeight);
} // namespace ControlLayout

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
    // Back on the control screen after a display change; a minimized window stays minimized.
    void place();

    // Maximized but leaving the work area, while its minimum fits there: maximize it again.
    static bool overflows(Qt::WindowStates states, const QRect &client, const QRect &available, const QSize &minimum);
    // A fit check's work area and its refit; tst_window stands in for a real screen.
    void setFitHooks(std::function<QRect()> available, std::function<void(const QRect &)> refit);

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    // Tab is a key like any other here, never a focus move.
    bool focusNextPrevChild(bool next) override;

private:
    // "control window: <why>: ..." with state, geometry, scale, screen and minimum size.
    void logGeometry(const QString &why);
    void keepOnScreen();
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
    // Coalesces a resize's log line; a fit check runs once after a burst of state, screen and scale changes.
    QTimer m_resizeLog;
    QTimer m_fitCheck;
    int m_refits = 0;
    std::function<QRect()> m_availableArea;
    std::function<void(const QRect &)> m_refit;
    QString m_coveredBy;
    bool m_picking = false;

    QPushButton *m_rehearsal = nullptr;
    QPushButton *m_concert = nullptr;
    ElidedLabel *m_title = nullptr;
    ElidedLabel *m_projector = nullptr;
    ElidedLabel *m_audio = nullptr;
    ElidedLabel *m_lastKey = nullptr;
    QPushButton *m_hungarian = nullptr;
    QPushButton *m_english = nullptr;
    ElidedLabel *m_modeBanner = nullptr;
    ElidedLabel *m_banner = nullptr;
    QPushButton *m_open = nullptr;
    QWidget *m_listHeader = nullptr;
    QScrollArea *m_scroll = nullptr;
    CueListView *m_list = nullptr;
    EditorPanel *m_editorPanel = nullptr;
    ElidedLabel *m_liveLabel = nullptr;
    ElidedLabel *m_nextLabel = nullptr;
    QLabel *m_liveBrief = nullptr;
    QLabel *m_nextBrief = nullptr;
    QGridLayout *m_previews = nullptr;
    BlackPreview *m_liveBlack = nullptr;
    BlackPreview *m_nextBlack = nullptr;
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
    ElidedLabel *m_status = nullptr;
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
