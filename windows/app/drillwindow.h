#pragma once

#include "drill.h"
#include "engine/engine.h"
#include "options.h"
#include "strings.h"

#include <QElapsedTimer>
#include <QPair>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <memory>
#include <optional>

// The drill's show: clips in play order and the concert's own pictures, read and never written.
struct DrillShow
{
    QString source;
    QStringList clips;
    std::vector<std::optional<LogoFile>> pictures;
    // English, for the log.
    QString problem;

    static DrillShow load(const QString &source);
};

class OutputWindow;
class PreviewWidget;
class QLabel;
class QScreen;
class RenderHub;

// The --drill harness on the laptop panel: the spike's control window on the engine, plus the hardware run 1 steps.
class DrillWindow : public QWidget
{
    Q_OBJECT

public:
    DrillWindow(const Options &options, const DrillShow &show, bool drill, const QString &logPath);
    ~DrillWindow() override;

    // Shows the control window, places the output and arms the first clip.
    void start();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    // Tab is a key like any other here, never a focus move.
    bool focusNextPrevChild(bool next) override;

private:
    using Info = QList<QPair<Strings::Id, QString>>;

    Slot freeSlot() const;
    QString go(const QElapsedTimer &pressed);
    void arm(int index);
    QString moveNext(int delta);
    QString togglePlay();
    QString seekLive(double seconds);
    QString parkNext(double seconds);
    QString toggleCover(const Cover &cover);
    QString quitPress();
    bool drillKey(const QKeyEvent *event, const QString &name);
    void answerDrill(bool yes);
    void startStep();
    void relayout();
    void hideOutput();
    void tick();
    void outputSwapped();
    void frameRendered(MpvPlayer *player);
    Info info() const;
    static QString logged(const Info &info);
    QString drillText() const;
    void refresh();

    Options m_options;
    DrillShow m_show;
    QString m_logPath;
    std::unique_ptr<RenderHub> m_hub;
    std::unique_ptr<Engine> m_engine;
    std::unique_ptr<OutputWindow> m_output;
    QString m_graphicsError;
    PreviewWidget *m_livePreview = nullptr;
    PreviewWidget *m_nextPreview = nullptr;
    QLabel *m_banner;
    QLabel *m_text;
    QPointer<QScreen> m_controlScreen;
    QPointer<QScreen> m_projector;

    std::optional<Slot> m_liveSlot;
    int m_liveClip = -1;
    bool m_livePlaying = false;
    int m_nextClip = -1;
    bool m_nextReady = false;
    bool m_nextFailed = false;
    double m_nextAt = 0;
    double m_nextDuration = 0;
    std::optional<Cover> m_cover;
    QString m_lastKey;
    QString m_lastGo;
    QString m_status;
    QString m_coveredBy;

    QElapsedTimer m_goPressed;
    bool m_awaitSwap = false;
    bool m_awaitFrame = false;
    bool m_newFrameRendered = false;
    double m_goPosition = 0;
    QElapsedTimer m_lastSwap;
    bool m_lastSwapPlaying = false;
    int m_liveRendersSinceSwap = 0;
    QElapsedTimer m_hiddenFor;
    QElapsedTimer m_quitPressed;
    bool m_quitting = false;
    QTimer m_tick;
    qint64 m_lastTick = 0;

    std::optional<Drill> m_drill;
    DrillMetrics m_metrics;
    int m_goCount = 0;
    QElapsedTimer m_stepTime;
    QStringList m_recentKeys;
    Info m_info;
};
