#include "advancedpanel.h"

#include "appinfo.h"
#include "appmodel.h"
#include "editorpanel.h"
#include "editstyle.h"
#include "log.h"
#include "platform/platform.h"
#include "preflightrunner.h"

#include <QApplication>
#include <QDateTime>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr int panelWidth = 760;
const QColor &warn = EditStyle::armed;
// The concert banner's orange, as the Mac panel's border.
const QColor unlocked(0xE8, 0x71, 0x0A);

// Takes every key, as the editor's fields do; Enter, Esc, a click elsewhere or another window gives them back.
class CountField : public EditField
{
public:
    CountField(AppModel *model, QWidget *keys, QWidget *parent) : EditField(model, keys, parent), m_keys(keys)
    {
        qApp->installEventFilter(this);
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Escape) {
            event->accept();
            endTyping();
            return;
        }
        EditField::keyPressEvent(event);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonPress && hasFocus() && watched->isWidgetType() && watched != this &&
            !isAncestorOf(static_cast<QWidget *>(watched)))
            endTyping();
        return EditField::eventFilter(watched, event);
    }

    // The window keeps its focus widget while another app is in front, so the show keys take it now.
    void focusOutEvent(QFocusEvent *event) override
    {
        if (event->reason() == Qt::ActiveWindowFocusReason)
            m_keys->setFocus(Qt::OtherFocusReason);
        EditField::focusOutEvent(event);
    }

private:
    QWidget *m_keys;
};

void setText(QLabel *label, const QString &text)
{
    if (label->text() != text)
        label->setText(text);
}

// A style sheet set again repolishes the widget, ten times a second here.
void setColour(QLabel *label, const QColor &colour, int pixels = 15)
{
    const QString style = QString("color:%1; font-size:%2px;").arg(colour.name()).arg(pixels);
    if (label->styleSheet() != style)
        label->setStyleSheet(style);
}

QLabel *label(QWidget *parent, const QColor &colour = EditStyle::fg, int pixels = 15)
{
    auto *result = new QLabel(parent);
    result->setTextFormat(Qt::PlainText);
    setColour(result, colour, pixels);
    return result;
}

QLabel *heading(QWidget *parent)
{
    auto *result = new QLabel(parent);
    result->setTextFormat(Qt::PlainText);
    result->setStyleSheet(
        QString("color:%1; font-size:13px; font-weight:600; padding-top:6px;").arg(EditStyle::dim.name()));
    return result;
}

QFont mono(int pixels)
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(pixels);
    return font;
}

QWidget *divider(QWidget *parent)
{
    auto *line = new QWidget(parent);
    line->setFixedHeight(1);
    line->setStyleSheet(QString("background:%1;").arg(EditStyle::line.name()));
    return line;
}
} // namespace

AdvancedPanel::AdvancedPanel(AppModel *model, QWidget *keys, QWidget *above, QWidget *below, QWidget *parent)
    : QFrame(parent), m_model(model), m_keys(keys), m_above(above), m_below(below)
{
    setObjectName("advanced");
    setStyleSheet(QString("QFrame#advanced { background:%1; border:2px solid %2; border-radius:8px; }")
                      .arg(EditStyle::panel.name(), unlocked.name()));
    setFocusPolicy(Qt::NoFocus);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(2, 2, 2, 2);
    column->setSpacing(0);

    auto *header = new QWidget(this);
    auto *top = new QHBoxLayout(header);
    top->setContentsMargins(14, 14, 14, 14);
    top->setSpacing(12);
    m_tag = label(header, Qt::white);
    m_tag->setStyleSheet(QString("background:%1; color:white; font-weight:700; font-size:15px; border-radius:3px; "
                                 "padding:1px 6px;")
                             .arg(unlocked.name()));
    top->addWidget(m_tag);
    m_version = label(header, EditStyle::dim);
    top->addWidget(m_version);
    top->addStretch();
    m_close = EditStyle::button(header);
    connect(m_close, &QPushButton::clicked, this, [this] { m_model->advanced().close(); });
    top->addWidget(m_close);
    column->addWidget(header);
    column->addWidget(divider(this));

    auto *body = new QWidget(this);
    auto *rows = new QVBoxLayout(body);
    rows->setContentsMargins(14, 14, 14, 14);
    rows->setSpacing(8);
    auto *system = new QGridLayout;
    system->setHorizontalSpacing(10);
    system->setVerticalSpacing(8);
    system->setColumnMinimumWidth(0, 190);
    system->setColumnStretch(1, 1);
    m_outputLabel = label(body, EditStyle::dim);
    m_output = label(body);
    m_rateLabel = label(body, EditStyle::dim);
    m_rate = label(body);
    m_memoryLabel = label(body, EditStyle::dim);
    m_memory = label(body);
    system->addWidget(m_outputLabel, 0, 0);
    system->addWidget(m_output, 0, 1);
    system->addWidget(m_rateLabel, 1, 0);
    system->addWidget(m_rate, 1, 1);
    system->addWidget(m_memoryLabel, 2, 0);
    system->addWidget(m_memory, 2, 1);
    rows->addLayout(system);

    m_timingsHeading = heading(body);
    rows->addWidget(m_timingsHeading);
    m_timings = label(body);
    rows->addWidget(m_timings);
    m_timingValues = label(body, EditStyle::dim, 13);
    m_timingValues->setFont(mono(13));
    rows->addWidget(m_timingValues);

    m_stressHeading = heading(body);
    rows->addWidget(m_stressHeading);
    auto *stress = new QHBoxLayout;
    stress->setSpacing(10);
    m_count = new CountField(m_model, keys, body);
    m_count->setFixedWidth(90);
    m_count->setValidator(new QIntValidator(1, int(StressRun::maxTotal), m_count));
    connect(m_count, &QLineEdit::textEdited, this,
            [this](const QString &text) { m_model->advanced().stressCount = text; });
    stress->addWidget(m_count);
    m_switches = label(body, EditStyle::dim);
    stress->addWidget(m_switches);
    m_stressButton = EditStyle::button(body);
    connect(m_stressButton, &QPushButton::clicked, this, &AdvancedPanel::startStress);
    stress->addWidget(m_stressButton);
    m_progress = label(body);
    stress->addWidget(m_progress);
    m_stressState = label(body);
    stress->addWidget(m_stressState);
    stress->addStretch();
    rows->addLayout(stress);
    m_stressStats = label(body);
    rows->addWidget(m_stressStats);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    m_cheatSheet = EditStyle::button(body);
    connect(m_cheatSheet, &QPushButton::clicked, this, [this] { m_model->openCheatSheet(); });
    buttons->addWidget(m_cheatSheet);
    m_keyMap = EditStyle::button(body);
    connect(m_keyMap, &QPushButton::clicked, this, [this] { m_model->revealKeyMap(); });
    buttons->addWidget(m_keyMap);
    m_copyLogs = EditStyle::button(body);
    connect(m_copyLogs, &QPushButton::clicked, this, &AdvancedPanel::copyLogs);
    buttons->addWidget(m_copyLogs);
    m_copied = label(body, EditStyle::dim, 13);
    m_copied->setWordWrap(true);
    buttons->addWidget(m_copied, 1);
    rows->addSpacing(6);
    rows->addLayout(buttons);

    m_updatesHeading = heading(body);
    rows->addWidget(m_updatesHeading);
    auto *updates = new QHBoxLayout;
    updates->setSpacing(10);
    m_checkUpdates = EditStyle::button(body);
    connect(m_checkUpdates, &QPushButton::clicked, this, [this] { m_model->checkForUpdates(); });
    updates->addWidget(m_checkUpdates);
    m_updateLine = label(body, EditStyle::dim);
    updates->addWidget(m_updateLine, 1);
    rows->addLayout(updates);

    auto *claude = heading(body);
    claude->setText(QStringLiteral("CLAUDE"));
    rows->addWidget(claude);
    m_claudeLabel = label(body, EditStyle::dim);
    rows->addWidget(m_claudeLabel);
    m_command = label(body, EditStyle::fg, 13);
    m_command->setFont(mono(13));
    m_command->setWordWrap(true);
    m_command->setText(m_claude.codeCommand());
    rows->addWidget(m_command);
    auto *copy = new QHBoxLayout;
    copy->setSpacing(10);
    m_copyCommand = EditStyle::button(body);
    connect(m_copyCommand, &QPushButton::clicked, this, [this] {
        m_claude.copyCodeCommand();
        refresh();
    });
    copy->addWidget(m_copyCommand);
    m_claudeNote = label(body);
    copy->addWidget(m_claudeNote, 1);
    rows->addLayout(copy);
    column->addWidget(body);
    column->addWidget(divider(this));

    m_logHeading = heading(this);
    m_logHeading->setContentsMargins(14, 4, 14, 0);
    column->addWidget(m_logHeading);
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setFocusPolicy(Qt::NoFocus);
    m_log->setFrameShape(QFrame::NoFrame);
    m_log->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_log->setFont(mono(12));
    m_log->setStyleSheet(
        QString("QPlainTextEdit { background:transparent; color:%1; padding:6px 10px; }").arg(EditStyle::dim.name()));
    column->addWidget(m_log, 1);

    hide();
    parent->installEventFilter(this);
    connect(m_model, &AppModel::changed, this, &AdvancedPanel::refresh);
}

AdvancedPanel::~AdvancedPanel()
{
    m_copier.waitForDone();
}

bool AdvancedPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parent() && event->type() == QEvent::Resize && isVisible())
        place();
    return QFrame::eventFilter(watched, event);
}

void AdvancedPanel::place()
{
    const int top = m_above->geometry().bottom() + 12;
    const int bottom = m_below->geometry().top() - 12;
    setGeometry(parentWidget()->width() - panelWidth - 12, top, panelWidth, std::max(200, bottom - top));
}

// The model ticks ten times a second; every label is set only when its text changes.
void AdvancedPanel::refresh()
{
    const Advanced &advanced = m_model->advanced();
    if (advanced.isOpen() != isVisible()) {
        if (!advanced.isOpen())
            m_count->endTyping();
        setVisible(advanced.isOpen());
        if (isVisible()) {
            m_logShown.clear();
            raise();
        }
    }
    if (!isVisible())
        return;
    place();
    const Texts s = m_model->texts();
    const bool concert = m_model->state().mode() == Mode::concert;
    setText(m_tag, s.advanced());
    setText(m_version, s.version() + ' ' + AppInfo::version);
    m_close->setText(s.close());

    setText(m_outputLabel, s.output());
    const std::optional<OutputStatus> &output = m_model->output();
    setText(m_output, !output            ? QStringLiteral("-")
                      : output->mirrored ? s.mirroring()
                      : output->attached ? s.display(output->name, m_model->outputDisplay().value_or(0))
                                         : s.noProjector());
    std::optional<Finding> rate;
    if (const PreflightRunner *runner = m_model->preflight()) {
        for (const Finding &finding : runner->systemFindings()) {
            if (!rate &&
                (finding.kind == Finding::Kind::refreshRate || finding.kind == Finding::Kind::betterRefreshRate))
                rate = finding;
        }
    }
    Finding rateKind;
    rateKind.severity = Severity::ok;
    rateKind.kind = Finding::Kind::refreshRate;
    setText(m_rateLabel, s.finding(rateKind));
    setText(m_rate, rate ? rate->detail : QString());
    m_rateLabel->setVisible(rate.has_value());
    m_rate->setVisible(rate.has_value());
    setText(m_memoryLabel, s.memory());
    setText(m_memory, s.memory(Advanced::megabytes(advanced.memory()), Advanced::megabytes(advanced.memoryAtLaunch())));

    setText(m_timingsHeading, s.goTimings(Advanced::goTimingCount).toUpper());
    const std::optional<TimingStats> go = advanced.goTimings().stats();
    setText(m_timings, go ? s.timings(*go) : s.noGoYet());
    QStringList values;
    for (const double value : advanced.goTimings().values())
        values << QString::number(value, 'f', 1);
    setText(m_timingValues, values.join("  "));

    setText(m_stressHeading, s.stressTest().toUpper());
    refreshStress();

    // They hand the focus to the browser or Explorer, so a concert never gets them; copying the logs does not.
    m_cheatSheet->setText(s.cheatSheet());
    m_cheatSheet->setEnabled(!concert);
    m_keyMap->setText(s.openKeyMap());
    m_keyMap->setEnabled(!concert);
    m_copyLogs->setText(s.copyLogs());
    m_copyLogs->setEnabled(!m_copying);
    setText(m_copied, m_copying                 ? s.copyingLogs()
                      : !m_copyResult           ? QString()
                      : m_copyResult->isEmpty() ? s.logsNotCopied()
                                                : s.logsCopied(*m_copyResult));
    setColour(m_copied, m_copyResult && m_copyResult->isEmpty() ? EditStyle::live : EditStyle::dim, 13);

    setText(m_updatesHeading, s.updates().toUpper());
    const UpdateChecker &updates = m_model->updates();
    m_checkUpdates->setText(s.checkForUpdates());
    m_checkUpdates->setEnabled(!concert && !updates.checking());
    QString line;
    if (updates.checking()) {
        line = s.checkingForUpdates();
    } else if (const std::optional<UpdateChecker::Result> &result = updates.result()) {
        if (const auto *failure = std::get_if<Update::Failure>(&*result))
            line = s.updateFailed(*failure);
        else if (const Update::Verdict &verdict = std::get<Update::Verdict>(*result))
            line = s.updateAvailable(verdict->first);
        else
            line = s.upToDate(updates.running());
    }
    setText(m_updateLine, line);

    setText(m_claudeLabel, s.claudeCodeCommand());
    m_copyCommand->setText(s.copyCommand());
    setText(m_claudeNote, m_claude.refused() ? s.extractFirst() : m_claude.copied() ? s.copied() : QString());
    setColour(m_claudeNote, m_claude.refused() ? warn : EditStyle::dim);

    setText(m_logHeading, s.logTail(Advanced::logLines).toUpper());
    const QString log = advanced.logTail().join('\n');
    if (log != m_logShown) {
        QScrollBar *bar = m_log->verticalScrollBar();
        // Starts at the newest line; no forced scroll, so older lines stay readable while new ones arrive.
        const bool follow = m_logShown.isEmpty() || bar->value() == bar->maximum();
        const int at = bar->value();
        m_log->setPlainText(log);
        bar->setValue(follow ? bar->maximum() : at);
        m_logShown = log;
    }
}

// Concert shows no field at all, so nothing in this panel can take the keyboard during a show.
void AdvancedPanel::refreshStress()
{
    const Texts s = m_model->texts();
    const Advanced &advanced = m_model->advanced();
    const bool concert = m_model->state().mode() == Mode::concert;
    const std::optional<StressRun> &run = advanced.stress();
    if (concert || advanced.stressRunning())
        m_count->endTyping();
    m_count->setVisible(!concert);
    m_count->setEnabled(!advanced.stressRunning());
    if (!m_count->hasFocus() && m_count->text() != advanced.stressCount)
        m_count->setText(advanced.stressCount);
    m_switches->setVisible(!concert);
    setText(m_switches, s.switches());
    m_stressButton->setText(advanced.stressRunning() ? s.stop() : s.start());
    m_stressButton->setEnabled(!concert);
    m_progress->setVisible(!concert && run.has_value());
    if (run)
        setText(m_progress, QString("%1 / %2").arg(run->done()).arg(run->total()));
    QString state;
    QColor colour = EditStyle::dim;
    if (concert) {
        state = s.stressRehearsalOnly();
        colour = warn;
    } else if (run) {
        state = run->running() ? s.stressRunning() : run->done() == run->total() ? s.stressDone() : s.stressStopped();
        colour = run->running() ? warn : EditStyle::dim;
    }
    setText(m_stressState, state);
    setColour(m_stressState, colour);
    const std::optional<TimingStats> stats = run ? run->stats() : std::nullopt;
    setText(m_stressStats, stats ? s.timings(*stats) : QString());
    m_stressStats->setVisible(stats.has_value());
}

void AdvancedPanel::startStress()
{
    Advanced &advanced = m_model->advanced();
    if (advanced.stressRunning()) {
        advanced.stopStress("Stop button");
        return;
    }
    // A key typed into a field never reaches the runner, so the show keys take the focus first.
    if (QWidget *focus = QApplication::focusWidget(); focus && focus != m_keys) {
        if (auto *field = dynamic_cast<EditField *>(focus))
            field->endTyping();
        else
            m_keys->setFocus(Qt::OtherFocusReason);
    }
    advanced.startStress();
}

// The owner brings the folder back from a hardware run; today's file is still being written, which Windows allows.
void AdvancedPanel::copyLogs()
{
    if (m_copying)
        return;
    m_copying = true;
    refresh();
    const QString folder = Platform::logsFolder();
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    const QDateTime now = QDateTime::currentDateTime();
    m_copier.start([this, folder, desktop, now] {
        std::optional<QString> result = Logs::copy(folder, desktop, now);
        // One file to send on; Windows' own zip refuses some folders under a user name with accents.
        if (result) {
            if (const std::optional<QString> zipped = Logs::zip(*result, Logs::zipName(now), Platform::tarProgram()))
                result = zipped;
            else
                logLine("logs: tar could not zip " + *result + ", the folder stays");
        }
        logLine(result ? "logs copied to " + *result : "logs: cannot copy " + folder + " to " + desktop);
        QMetaObject::invokeMethod(this, [this, result] { copied(result); }, Qt::QueuedConnection);
    });
}

void AdvancedPanel::copied(const std::optional<QString> &folder)
{
    m_copying = false;
    m_copyResult = folder.value_or(QString());
    refresh();
}
