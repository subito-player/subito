#include "drillwindow.h"

#include "appinfo.h"
#include "engine/outputwindow.h"
#include "engine/previewwidget.h"
#include "engine/renderhub.h"
#include "log.h"
#include "paths.h"
#include "platform/platform.h"
#include "showdocument.h"
#include "strings.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QScreen>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

using Strings::get;

namespace {
constexpr int idleStepSeconds = 15 * 60;

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

QString clock(double seconds)
{
    const int whole = std::max(0, static_cast<int>(seconds));
    return QString("%1:%2").arg(whole / 60).arg(whole % 60, 2, 10, QChar('0'));
}

QString red(const QString &text)
{
    return QString("<span style=\"color:#ff5050\">%1</span>").arg(text.toHtmlEscaped());
}

QString amber(const QString &text)
{
    return QString("<span style=\"color:#ffb000\">%1</span>").arg(text.toHtmlEscaped());
}

QString describe(const QScreen *screen)
{
    const QSize pixels = screen->geometry().size() * screen->devicePixelRatio();
    return QString("%1 %2, %3x%4 @ %5 Hz, %6%")
        .arg(screen->name(), screen->model())
        .arg(pixels.width())
        .arg(pixels.height())
        .arg(screen->refreshRate(), 0, 'f', 2)
        .arg(qRound(screen->devicePixelRatio() * 100));
}
} // namespace

DrillShow DrillShow::load(const QString &source)
{
    DrillShow show;
    show.source = source;
    show.pictures.resize(pictureCount);
    try {
        const ShowDocument document = ShowDocument::loadReadOnly(paths::internal(QFileInfo(source).absoluteFilePath()));
        for (const Cue &cue : document.cues()) {
            if (cue.kind == Cue::Kind::clip)
                show.clips << cue.url;
        }
        const auto pictures = Pictures::merge(SlotSet(), document.concert(), document.url());
        for (int i = 0; i < pictureCount; ++i)
            show.pictures[i] = pictures[i] ? std::optional(pictures[i]->file) : std::nullopt;
    } catch (const ShowError &error) {
        show.problem = error.description();
    }
    if (show.clips.isEmpty() && show.problem.isEmpty())
        show.problem = "No clips in " + source;
    return show;
}

DrillWindow::DrillWindow(const Options &options, const DrillShow &show, bool drill, const QString &logPath)
    : m_options(options), m_show(show), m_logPath(logPath), m_hub(std::make_unique<RenderHub>())
{
    setWindowTitle(AppInfo::name);
    QPalette palette = this->palette();
    palette.setColor(QPalette::Window, QColor(20, 20, 20));
    palette.setColor(QPalette::WindowText, QColor(230, 230, 230));
    setPalette(palette);
    setAutoFillBackground(true);
    setFocusPolicy(Qt::StrongFocus);
    if (drill)
        m_drill.emplace();

    QString error;
    if (m_hub->start(&error)) {
        logLine("graphics: " + m_hub->glInfo());
        m_engine =
            std::make_unique<Engine>(m_hub.get(), options.mpv, Platform::exeFolder() + '/' + AppInfo::name + "-mpv-");
        if (!m_engine->start(&error))
            m_engine.reset();
    }
    if (!m_engine) {
        m_graphicsError = error;
        logLine("graphics failed, no output: " + error);
    }

    QFont font("Consolas");
    font.setStyleHint(QFont::Monospace);
    font.setPointSize(12);
    m_banner = new QLabel(this);
    m_banner->setWordWrap(true);
    m_banner->setTextFormat(Qt::RichText);
    m_banner->setFont(font);
    m_banner->setVisible(drill);
    m_text = new QLabel(this);
    m_text->setTextFormat(Qt::RichText);
    m_text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_text->setFont(font);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addWidget(m_banner);
    if (m_engine) {
        m_livePreview = new PreviewWidget(m_engine->compositor(), {}, this);
        m_nextPreview = new PreviewWidget(
            m_engine->compositor(),
            [this] {
                return std::optional<Compositor::Layer>({Compositor::Layer::Player, m_engine->player(freeSlot()), {}});
            },
            this);
        auto *previews = new QHBoxLayout;
        for (PreviewWidget *preview : {m_livePreview, m_nextPreview}) {
            preview->setFixedSize(384, 216);
            previews->addWidget(preview);
        }
        previews->addStretch();
        layout->addLayout(previews);

        m_output = std::make_unique<OutputWindow>(m_engine->compositor());
        connect(m_output.get(), &QOpenGLWindow::frameSwapped, this, &DrillWindow::outputSwapped);
        connect(m_hub.get(), &RenderHub::frameRendered, this, &DrillWindow::frameRendered);
        connect(m_engine.get(), &Engine::armedReady, this, [this](Slot slot, const QString &file, double duration) {
            if (slot != freeSlot() || m_nextClip < 0 || file != m_show.clips.at(m_nextClip))
                return;
            m_nextReady = true;
            m_nextDuration = duration;
            refresh();
        });
        connect(m_engine.get(), &Engine::loadError, this, [this](Slot slot, const QString &file, LoadFailure failure) {
            if (failure == LoadFailure::PictureUnconfirmed)
                m_status = get(Strings::ParkUnconfirmed).arg(fileName(file));
            else if (slot == freeSlot() && m_nextClip >= 0 && file == m_show.clips.at(m_nextClip))
                m_nextFailed = true;
            refresh();
        });
        connect(m_engine.get(), &Engine::liveEnded, this, [this](Slot slot) {
            if (m_liveSlot == slot)
                m_livePlaying = false;
            refresh();
        });
        connect(m_engine.get(), &Engine::loopFailed, this, [this](const QString &file) {
            m_status = get(Strings::LoopFailed).arg(fileName(file));
            refresh();
        });
        m_engine->setPictures(m_show.pictures);
    }
    layout->addWidget(m_text, 1);

    connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
        logLine("display added: " + describe(screen));
        relayout();
    });
    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        logLine("display removed: " + screen->name());
        if (screen == m_projector) {
            m_projector = nullptr;
            hideOutput();
        }
        // The removed screen is still listed until this signal returns.
        QTimer::singleShot(0, this, [this] { relayout(); });
    });
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, [this](QScreen *screen) {
        logLine("main display is now " + screen->name());
        relayout();
    });
    m_tick.setInterval(500);
    connect(&m_tick, &QTimer::timeout, this, &DrillWindow::tick);
}

DrillWindow::~DrillWindow()
{
    // Everything drawing the shared textures goes before the engine and the hub that own them.
    delete m_livePreview;
    delete m_nextPreview;
    m_output.reset();
    m_engine.reset();
    m_hub.reset();
}

void DrillWindow::start()
{
    // The laptop panel is the main display at launch; the output never goes to this screen.
    QScreen *primary = QGuiApplication::primaryScreen();
    m_controlScreen = primary;
    logLine(QString("%1 screens, control on %2").arg(QGuiApplication::screens().size()).arg(describe(primary)));
    winId();
    windowHandle()->setScreen(primary);
    move(primary->availableGeometry().topLeft());
    showMaximized();
    relayout();
    if (!m_show.clips.isEmpty())
        arm(0);
    else
        m_status = get(Strings::NoClips).arg(m_show.source);
    m_lastTick = QDateTime::currentMSecsSinceEpoch();
    m_tick.start();
    activateWindow();
    setFocus();
    if (m_drill) {
        logLine("drill: start; " + logged(info()));
        startStep();
    }
    refresh();
}

Slot DrillWindow::freeSlot() const
{
    return m_liveSlot == Slot::a ? Slot::b : Slot::a;
}

void DrillWindow::keyPressEvent(QKeyEvent *event)
{
    QElapsedTimer pressed;
    pressed.start();
    const int key = event->key();
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    const QString name = QKeySequence(event->keyCombination()).toString();
    logLine(QString("key %1%2 (%3)").arg(name, event->isAutoRepeat() ? " repeat" : "", Platform::keyDetails(event)));
    if (m_drill && !m_drill->done() && drillKey(event, name))
        return;
    const bool arrow = key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Up || key == Qt::Key_Down;
    if (event->isAutoRepeat() && !arrow)
        return;
    const double step = modifiers & Qt::ShiftModifier ? 30 : 5;
    QString action;
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        action = go(pressed);
        break;
    case Qt::Key_Up:
    case Qt::Key_Down:
        action = moveNext(key == Qt::Key_Up ? -1 : 1);
        break;
    case Qt::Key_Space:
        action = togglePlay();
        break;
    case Qt::Key_Left:
    case Qt::Key_Right: {
        const double delta = key == Qt::Key_Left ? -step : step;
        action = modifiers & Qt::AltModifier ? parkNext(delta) : seekLive(delta);
        break;
    }
    case Qt::Key_Home:
        action = "nothing live";
        if (m_liveSlot && m_engine) {
            m_engine->seekTo(*m_liveSlot, 0);
            action = "restart";
        }
        break;
    case Qt::Key_B:
        action = toggleCover(Cover::black());
        break;
    case Qt::Key_L:
        action = toggleCover(Cover::logo(modifiers & Qt::ShiftModifier ? 2 : 1));
        break;
    case Qt::Key_Q:
        action = modifiers & Qt::ControlModifier ? quitPress() : "not used";
        break;
    case Qt::Key_Escape:
        action = "nothing";
        break;
    default:
        action = "not used";
        break;
    }
    m_lastKey = name + ": " + action;
    logLine("action " + m_lastKey);
    refresh();
}

// Y and N answer a step; in the key step every key is only shown, and Ctrl+Y or Ctrl+N answer.
bool DrillWindow::drillKey(const QKeyEvent *event, const QString &name)
{
    ++m_metrics.keys;
    const bool keyStep = m_drill->is("keys");
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    const Qt::KeyboardModifiers wanted = keyStep ? Qt::ControlModifier : Qt::NoModifier;
    if ((event->key() == Qt::Key_Y || event->key() == Qt::Key_N) && modifiers == wanted && !event->isAutoRepeat()) {
        answerDrill(event->key() == Qt::Key_Y);
        return true;
    }
    if (!keyStep || (event->key() == Qt::Key_Q && modifiers == Qt::ControlModifier))
        return false;
    m_recentKeys.prepend(name + "  " + Platform::keyDetails(event));
    while (m_recentKeys.size() > 8)
        m_recentKeys.removeLast();
    refresh();
    return true;
}

void DrillWindow::answerDrill(bool yes)
{
    QString numbers = m_metrics.summary(Platform::blockedMoves());
    if (m_drill->is("cursor"))
        numbers += "; cursor kept on " + Platform::cursorClip();
    if (m_drill->is("fill") || m_drill->is("unplug") || m_drill->is("numbers"))
        numbers += "; " + logged(info());
    const bool leavingBorder = m_drill->is("border");
    m_drill->answer(yes, numbers);
    if (m_output && leavingBorder)
        Platform::setBorder(m_output.get(), m_options.style.border);
    if (m_output && m_drill->is("border"))
        Platform::setBorder(m_output.get(), true);
    startStep();
    refresh();
}

void DrillWindow::startStep()
{
    m_metrics = DrillMetrics();
    m_metrics.blockedAtStart = Platform::blockedMoves();
    m_goCount = 0;
    m_recentKeys.clear();
    m_stepTime.start();
    if (m_drill->is("numbers"))
        m_info = info();
}

QString DrillWindow::go(const QElapsedTimer &pressed)
{
    if (!m_engine)
        return "GO refused: no graphics";
    if (m_nextClip < 0) {
        m_status = get(Strings::GoNothingNext);
        return "GO refused: nothing is NEXT";
    }
    if (m_nextFailed) {
        m_status = get(Strings::GoCannotPlay);
        return "GO refused: NEXT cannot play";
    }
    if (!m_nextReady) {
        m_status = get(Strings::GoNotReady);
        return "GO refused: NEXT not ready";
    }
    const Slot next = freeSlot();
    const std::optional<Slot> old = m_liveSlot;
    // Show first, so nothing in between ever shows the old item; then the cover cuts, as GO's does.
    Effects effects{Effect::show(Base::clip(next))};
    if (m_cover)
        effects.push_back(Effect::setCover(std::nullopt));
    effects.push_back(Effect::play(next));
    if (old)
        effects.push_back(Effect::pause(*old));
    m_engine->apply(effects);
    m_cover.reset();
    m_liveSlot = next;
    m_liveClip = m_nextClip;
    m_livePlaying = true;
    m_goPressed = pressed;
    m_awaitSwap = m_output && m_output->isVisible();
    m_awaitFrame = m_awaitSwap;
    m_newFrameRendered = false;
    m_goPosition = m_engine->player(next)->position();
    ++m_goCount;
    const QString file = m_show.clips.at(m_liveClip);
    m_status = get(Strings::Playing).arg(fileName(file));
    m_lastGo = QString("effects %1 ms").arg(pressed.nsecsElapsed() / 1e6, 0, 'f', 1);
    logLine(QString("GO %1 on %2: effects done %3 ms after the key")
                .arg(fileName(file), slotName(next))
                .arg(pressed.nsecsElapsed() / 1e6, 0, 'f', 1));
    // The harness wraps around, so 30 GOs fit in a five-clip sample.
    arm((m_liveClip + 1) % m_show.clips.size());
    return "GO";
}

void DrillWindow::arm(int index)
{
    m_nextClip = index;
    m_nextReady = false;
    m_nextFailed = false;
    m_nextAt = 0;
    m_nextDuration = 0;
    if (index >= 0 && m_engine)
        m_engine->load(freeSlot(), m_show.clips.at(index), 0);
    if (m_nextPreview)
        m_nextPreview->update();
}

QString DrillWindow::moveNext(int delta)
{
    if (m_show.clips.isEmpty())
        return "no clips";
    const int from = m_nextClip >= 0 ? m_nextClip : m_liveClip;
    const int to = std::clamp(from + delta, 0, static_cast<int>(m_show.clips.size()) - 1);
    if (to == m_nextClip)
        return "NEXT unchanged";
    arm(to);
    return "NEXT " + fileName(m_show.clips.at(to));
}

QString DrillWindow::togglePlay()
{
    if (!m_liveSlot || !m_engine)
        return "nothing live";
    m_livePlaying = !m_livePlaying;
    if (m_livePlaying)
        m_engine->play(*m_liveSlot);
    else
        m_engine->pause(*m_liveSlot);
    return m_livePlaying ? "play" : "pause";
}

QString DrillWindow::seekLive(double seconds)
{
    if (!m_liveSlot || !m_engine)
        return "nothing live";
    m_engine->seekBy(*m_liveSlot, seconds);
    return QString("seek live %1 s").arg(seconds);
}

// Before the load lands only nothing moves; after it, GO waits until the engine reports the park landed.
QString DrillWindow::parkNext(double seconds)
{
    if (!m_engine || m_nextClip < 0 || !m_engine->isReady(freeSlot()))
        return "park refused: NEXT not loaded";
    const double end = std::isfinite(m_nextDuration) ? std::max(0.0, m_nextDuration - 0.5) : 1e9;
    const double target = std::clamp(m_nextAt + seconds, 0.0, end);
    if (target == m_nextAt)
        return "park unchanged";
    m_nextAt = target;
    m_nextReady = false;
    m_engine->seekTo(freeSlot(), target);
    return QString("park NEXT at %1").arg(clock(target));
}

QString DrillWindow::toggleCover(const Cover &cover)
{
    if (!m_engine)
        return "cover refused: no graphics";
    // A stray press never blacks out the show: a logo comes on only if it loaded; off always works.
    if (cover.kind == Cover::Kind::logo && m_cover != cover && !m_engine->showable(int(cover.number))) {
        m_status = get(Strings::LogoRefused).arg(cover.number);
        return QString("logo %1 refused").arg(cover.number);
    }
    m_cover = m_cover == cover ? std::nullopt : std::optional<Cover>(cover);
    m_engine->setCover(m_cover);
    if (!m_cover)
        return "cover off";
    return cover.kind == Cover::Kind::black ? QString("black on") : QString("logo %1 on").arg(cover.number);
}

QString DrillWindow::quitPress()
{
    if (m_quitPressed.isValid() && m_quitPressed.elapsed() < 3000) {
        m_quitting = true;
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(0); });
        return "quit";
    }
    m_quitPressed.start();
    m_status = get(Strings::QuitAgain);
    return "quit needs a second press";
}

void DrillWindow::closeEvent(QCloseEvent *event)
{
    if (m_quitting) {
        event->accept();
        return;
    }
    // Alt+F4 and the close button count as a Ctrl+Q press, so one stray close never stops the show.
    event->ignore();
    m_lastKey = "close: " + quitPress();
    logLine("action " + m_lastKey);
    refresh();
}

void DrillWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::ActivationChange) {
        logLine(isActiveWindow() ? "keys reach the app again" : "keys NOT reaching the app (focus lost)");
        refresh();
    }
    QWidget::changeEvent(event);
}

bool DrillWindow::focusNextPrevChild(bool)
{
    return false;
}

void DrillWindow::relayout()
{
    if (!m_controlScreen)
        m_controlScreen = QGuiApplication::primaryScreen();
    QScreen *found = nullptr;
    for (QScreen *screen : QGuiApplication::screens()) {
        connect(screen, &QScreen::geometryChanged, this, &DrillWindow::relayout, Qt::UniqueConnection);
        if (!found && screen != m_controlScreen)
            found = screen;
    }
    if (found != m_projector)
        logLine(found ? "projector: " + describe(found) : QString("projector: missing"));
    m_projector = found;
    if (!m_output) {
        refresh();
        return;
    }
    if (!found) {
        hideOutput();
        refresh();
        return;
    }
    Platform::placeOutput(m_output.get(), found, m_options.style);
    m_hub->setRenderSize(Platform::clientPixels(m_output.get()));
    if (m_hiddenFor.isValid()) {
        const QString after = QString("%1 s").arg(m_hiddenFor.elapsed() / 1000.0, 0, 'f', 1);
        m_metrics.restored << after;
        logLine("output: shown again after " + after);
        m_hiddenFor.invalidate();
    }
    refresh();
}

void DrillWindow::hideOutput()
{
    if (!m_output || !m_output->isVisible())
        return;
    m_output->hide();
    m_hiddenFor.start();
    ++m_metrics.hidden;
    logLine("output: hidden, no projector");
}

void DrillWindow::tick()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double gap = (now - m_lastTick) / 1000.0;
    if (gap > 2)
        logLine(QString("tick gap %1 s (sleep or a stall)").arg(gap, 0, 'f', 1));
    m_metrics.longestGap = std::max(m_metrics.longestGap, gap);
    m_lastTick = now;
    if (m_output && m_output->isVisible()) {
        const QString coveredBy = Platform::keepOnTop(m_output.get()).join(", ");
        if (coveredBy != m_coveredBy) {
            logLine(coveredBy.isEmpty() ? "output: on top again" : "output: covered by " + coveredBy);
            if (!coveredBy.isEmpty())
                ++m_metrics.covered;
        }
        m_coveredBy = coveredBy;
    }
    if (m_controlScreen && m_projector)
        Platform::clipCursor(m_controlScreen);
    refresh();
}

void DrillWindow::frameRendered(MpvPlayer *player)
{
    if (m_nextPreview && player == m_engine->player(freeSlot()))
        m_nextPreview->update();
    if (!m_liveSlot || player != m_engine->player(*m_liveSlot) || !m_output || !m_output->isVisible())
        return;
    ++m_liveRendersSinceSwap;
    if (m_awaitFrame && player->position() > m_goPosition)
        m_newFrameRendered = true;
}

void DrillWindow::outputSwapped()
{
    const double sinceKey = m_goPressed.isValid() ? m_goPressed.nsecsElapsed() / 1e6 : 0;
    if (m_awaitSwap) {
        m_awaitSwap = false;
        m_metrics.swaps << sinceKey;
        m_lastGo = QString("swap %1 ms").arg(sinceKey, 0, 'f', 1);
        logLine(QString("GO: output showed the new item %1 ms after the key").arg(sinceKey, 0, 'f', 1));
    }
    if (m_awaitFrame && m_newFrameRendered) {
        m_awaitFrame = false;
        m_metrics.firstFrames << sinceKey;
        m_lastGo += QString(", first new frame %1 ms").arg(sinceKey, 0, 'f', 1);
        logLine(QString("GO: output showed the first new frame %1 ms after the key").arg(sinceKey, 0, 'f', 1));
    }
    if (m_lastSwap.isValid() && m_lastSwapPlaying && m_livePlaying)
        m_metrics.addInterval(m_lastSwap.nsecsElapsed() / 1e6);
    m_lastSwap.start();
    m_lastSwapPlaying = m_livePlaying;
    if (m_liveRendersSinceSwap > 1)
        m_metrics.dropped += m_liveRendersSinceSwap - 1;
    m_liveRendersSinceSwap = 0;
}

// EDID identity, refresh rates, power, sound device, graphics and output rectangles: the drill's numbers.
DrillWindow::Info DrillWindow::info() const
{
    Info parts;
    if (m_projector) {
        parts.append({Strings::InfoTv,
                      QString("%1 %2, serial %3")
                          .arg(m_projector->manufacturer(), m_projector->model(), m_projector->serialNumber())});
        parts.append({Strings::InfoRates, Platform::refreshRates(m_projector)});
    } else {
        parts.append({Strings::InfoTv, Strings::logText(Strings::TvMissing)});
    }
    parts.append({Strings::InfoPower, Platform::power()});
    parts.append({Strings::InfoSound, Platform::audioDevice()});
    parts.append({Strings::LabelGraphics, m_engine ? m_hub->glInfo() : m_graphicsError});
    if (m_output && m_output->isVisible())
        parts.append({Strings::InfoOutput, Platform::outputRects(m_output.get())});
    return parts;
}

QString DrillWindow::logged(const Info &info)
{
    QStringList parts;
    for (const auto &[label, value] : info)
        parts << Strings::logText(label) + ' ' + value;
    return parts.join("; ");
}

QString DrillWindow::drillText() const
{
    if (m_drill->done())
        return "<b>" + get(Strings::DrillDone).toHtmlEscaped() + "</b>";
    const DrillStep &step = m_drill->step();
    QStringList lines;
    lines << "<b>" +
                 get(Strings::DrillStep)
                     .arg(m_drill->number())
                     .arg(Drill::steps().size())
                     .arg(Strings::pick(step.titleHungarian, step.titleEnglish))
                     .toHtmlEscaped() +
                 "</b>";
    lines << Strings::pick(step.questionHungarian, step.questionEnglish).toHtmlEscaped();
    if (m_drill->is("go30"))
        lines << get(Strings::DrillGoCount).arg(m_goCount).toHtmlEscaped();
    if (m_drill->is("idle"))
        lines
            << get(Strings::DrillTimeLeft).arg(clock(idleStepSeconds - m_stepTime.elapsed() / 1000.0)).toHtmlEscaped();
    if (m_drill->is("keys")) {
        lines << get(Strings::DrillKeyCount).arg(m_metrics.keys).toHtmlEscaped();
        for (const QString &key : m_recentKeys)
            lines << "&nbsp;&nbsp;" + key.toHtmlEscaped();
    }
    if (m_drill->is("numbers")) {
        for (const auto &[label, value] : m_info)
            lines << "&nbsp;&nbsp;" + (get(label) + ' ' + value).toHtmlEscaped();
    }
    lines << amber(get(m_drill->is("keys") ? Strings::DrillAnswerCtrl : Strings::DrillAnswer));
    return lines.join("<br>");
}

void DrillWindow::refresh()
{
    if (m_drill)
        m_banner->setText(drillText());
    const auto row = [](Strings::Id label, const QString &html) {
        return get(label).leftJustified(18).toHtmlEscaped() + html;
    };
    QStringList lines;
    lines << QString("<b>%1</b>  %2 %3").arg(get(Strings::Heading).toHtmlEscaped(), AppInfo::name, AppInfo::version);
    lines << get(Strings::KeyHelp).toHtmlEscaped();
    lines << "";
    QString projector = red(get(Strings::TvMissing));
    if (m_projector) {
        projector = describe(m_projector).toHtmlEscaped();
        if (!m_coveredBy.isEmpty())
            projector += ", " + red(get(Strings::CoveredBy).arg(m_coveredBy));
    }
    lines << row(Strings::LabelTv, projector);
    lines << row(Strings::LabelKeys,
                 isActiveWindow() ? get(Strings::KeysReach).toHtmlEscaped() : red(get(Strings::KeysLost)));
    QString cover = get(Strings::CoverNone);
    if (m_cover)
        cover = m_cover->kind == Cover::Kind::black ? get(Strings::CoverBlack)
                                                    : get(Strings::CoverLogo).arg(m_cover->number);
    lines << row(Strings::LabelCover, cover.toHtmlEscaped());
    lines << row(Strings::LabelLastKey, m_lastKey.toHtmlEscaped());
    lines << row(Strings::LabelLastGo, m_lastGo.toHtmlEscaped());
    lines << row(Strings::LabelStatus, m_status.toHtmlEscaped());
    lines << row(Strings::LabelGraphics,
                 m_engine ? m_hub->glInfo().toHtmlEscaped() : red(get(Strings::GraphicsFailed).arg(m_graphicsError)));
    lines << "";
    lines << get(Strings::ClipsFrom).arg(m_show.source).toHtmlEscaped();
    for (int i = 0; i < m_show.clips.size(); ++i) {
        QString marker = "      ";
        QString state;
        if (i == m_liveClip && m_liveSlot && m_engine) {
            const MpvPlayer *live = m_engine->player(*m_liveSlot);
            marker = red("LIVE  ");
            const Strings::Id word = live->atEnd()   ? Strings::StateEnded
                                     : m_livePlaying ? Strings::StatePlaying
                                                     : Strings::StatePaused;
            state = (get(word) + ' ' + clock(live->position())).toHtmlEscaped();
        }
        if (i == m_nextClip) {
            if (i != m_liveClip)
                marker = amber("NEXT  ");
            const QString ready = m_nextFailed  ? red(get(Strings::StateCannotPlay))
                                  : m_nextReady ? (get(Strings::StateReady) + ' ' + clock(m_nextAt)).toHtmlEscaped()
                                                : get(Strings::StateLoading).toHtmlEscaped();
            state += (state.isEmpty() ? "" : ", NEXT: ") + ready;
        }
        lines << marker + fileName(m_show.clips.at(i)).leftJustified(32).toHtmlEscaped() + state;
    }
    lines << "";
    lines << row(Strings::LabelLog, m_logPath.isEmpty() ? red(get(Strings::LogMissing)) : m_logPath.toHtmlEscaped());
    m_text->setText("<pre>" + lines.join('\n') + "</pre>");
}
