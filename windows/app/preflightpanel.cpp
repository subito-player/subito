#include "preflightpanel.h"

#include "appmodel.h"
#include "editstyle.h"
#include "log.h"
#include "platform/platform.h"
#include "preflightrunner.h"

#include <QCheckBox>
#include <QDateTime>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <algorithm>

namespace {
using EditStyle::dim;
using EditStyle::fg;
using EditStyle::line;
using EditStyle::live;
using EditStyle::panel;
using EditStyle::raise;
// The status line's green and amber, as controlwindow.cpp's Palette.
const QColor ok(0x3C, 0xCF, 0x6B);
const QColor &warn = EditStyle::armed;

const Texts::ManualCheck manualChecks[] = {Texts::ManualCheck::doNotDisturb, Texts::ManualCheck::updates,
                                           Texts::ManualCheck::background, Texts::ManualCheck::backup};

QString colour(Severity severity)
{
    return (severity == Severity::ok ? ok : severity == Severity::warn ? warn : live).name();
}

QPushButton *button(QWidget *parent)
{
    auto *result = new QPushButton(parent);
    result->setFocusPolicy(Qt::NoFocus);
    result->setCursor(Qt::PointingHandCursor);
    result->setStyleSheet(QString("QPushButton { background:%1; color:%2; border:1px solid %3; border-radius:5px; "
                                  "padding:3px 10px; font-weight:600; font-size:14px; }")
                              .arg(raise.name(), fg.name(), line.name()));
    return result;
}

QLabel *heading(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text.toUpper(), parent);
    label->setStyleSheet(QString("color:%1; font-size:13px; font-weight:600; padding-top:4px;").arg(dim.name()));
    return label;
}
} // namespace

PreflightPanel::PreflightPanel(AppModel *model, QWidget *statusLine, QWidget *parent)
    : QFrame(parent), m_model(model), m_statusLine(statusLine)
{
    setObjectName("preflight");
    setStyleSheet(QString("QFrame#preflight { background:%1; border:1px solid %2; border-radius:8px; } "
                          "QLabel { color:%3; font-size:15px; } QCheckBox { color:%3; font-size:15px; }")
                      .arg(panel.name(), line.name(), fg.name()));
    setFocusPolicy(Qt::NoFocus);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(1, 1, 1, 1);
    column->setSpacing(0);
    m_header = new QWidget(this);
    auto *top = new QHBoxLayout(m_header);
    top->setContentsMargins(14, 14, 14, 14);
    m_title = new QLabel(m_header);
    m_title->setStyleSheet("font-size:17px; font-weight:700;");
    top->addWidget(m_title);
    top->addStretch();
    m_close = button(m_header);
    connect(m_close, &QPushButton::clicked, this, &PreflightPanel::toggle);
    top->addWidget(m_close);
    column->addWidget(m_header);
    auto *divider = new QWidget(this);
    divider->setFixedHeight(1);
    divider->setStyleSheet(QString("background:%1;").arg(line.name()));
    column->addWidget(divider);

    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background:transparent; }");
    m_content = new QWidget(scroll);
    auto *body = new QVBoxLayout(m_content);
    body->setContentsMargins(14, 14, 14, 14);
    body->setSpacing(10);
    m_rows = new QVBoxLayout;
    m_rows->setSpacing(10);
    body->addLayout(m_rows);
    for (const Texts::ManualCheck check : manualChecks) {
        // Clicks only: Space and Enter stay show keys.
        auto *tick = new QCheckBox(m_content);
        tick->setFocusPolicy(Qt::NoFocus);
        tick->setCursor(Qt::PointingHandCursor);
        m_ticks.push_back({tick, check});
    }
    auto *byHand = heading({}, m_content);
    byHand->setObjectName("byHand");
    body->addWidget(byHand);
    for (const auto &[tick, check] : m_ticks)
        body->addWidget(tick);
    auto *logs = new QHBoxLayout;
    m_copy = button(m_content);
    connect(m_copy, &QPushButton::clicked, this, &PreflightPanel::copyLogs);
    logs->addWidget(m_copy);
    m_copied = new QLabel(m_content);
    m_copied->setTextFormat(Qt::PlainText);
    m_copied->setWordWrap(true);
    logs->addWidget(m_copied, 1);
    body->addSpacing(6);
    body->addLayout(logs);
    body->addStretch();
    scroll->setWidget(m_content);
    column->addWidget(scroll, 1);

    setFixedWidth(640);
    hide();
    parent->installEventFilter(this);
    connect(m_model, &AppModel::changed, this, &PreflightPanel::refresh);
}

PreflightPanel::~PreflightPanel()
{
    m_copier.waitForDone();
}

void PreflightPanel::toggle()
{
    setVisible(!isVisible());
    if (!isVisible())
        return;
    m_shown.clear();
    m_model->checkAgain();
    refresh();
    raise();
}

bool PreflightPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parent() && event->type() == QEvent::Resize && isVisible())
        place();
    return QFrame::eventFilter(watched, event);
}

void PreflightPanel::place()
{
    const int bottom = m_statusLine->geometry().top() - 12;
    const int wanted = m_header->sizeHint().height() + 1 + m_content->sizeHint().height() + 2;
    const int height = std::max(120, std::min({560, wanted, bottom - 12}));
    setGeometry(12, bottom - height, 640, height);
}

QWidget *PreflightPanel::row(const QString &dot, const QString &heading, const QString &title, const QString &detail)
{
    auto *widget = new QWidget(m_content);
    auto *layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    auto *mark = new QLabel(QString("<span style=\"color:%1\">●</span>").arg(dot), widget);
    mark->setAlignment(Qt::AlignTop);
    layout->addWidget(mark);
    QString text;
    if (!heading.isEmpty())
        text += "<b>" + heading.toHtmlEscaped() + "</b><br>";
    text += title.toHtmlEscaped();
    if (!detail.isEmpty())
        text +=
            QString("<br><span style=\"color:%1; font-size:13px\">%2</span>").arg(dim.name(), detail.toHtmlEscaped());
    auto *label = new QLabel(text, widget);
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    layout->addWidget(label, 1);
    return widget;
}

// Rebuilt only when what it says changes: the model ticks ten times a second.
void PreflightPanel::refresh()
{
    if (!isVisible())
        return;
    const Texts s = m_model->texts();
    const PreflightRunner *runner = m_model->preflight();
    const std::vector<Cue> &cues = m_model->state().cues();
    struct Line
    {
        QString dot, heading, title, detail;
    };
    std::vector<std::pair<QString, std::vector<Line>>> sections;
    if (!cues.empty()) {
        std::vector<Line> lines;
        const std::vector<Finding> &findings = runner ? runner->showFindings() : std::vector<Finding>();
        const auto clips =
            std::count_if(cues.begin(), cues.end(), [](const Cue &cue) { return cue.kind == Cue::Kind::clip; });
        const bool cueFinding = std::any_of(findings.begin(), findings.end(),
                                            [](const Finding &finding) { return bool(finding.cueIndex); });
        if (runner && runner->checking())
            lines.push_back({dim.name(), {}, s.checking(), {}});
        else if (clips > 0 && !cueFinding)
            lines.push_back({ok.name(), {}, s.everyClipPlays(int(clips)), {}});
        for (const Finding &finding : findings) {
            const bool known = finding.cueIndex && *finding.cueIndex >= 0 && *finding.cueIndex < int(cues.size());
            lines.push_back({colour(finding.severity), known ? s.title(cues[*finding.cueIndex]) : QString(),
                             s.finding(finding), finding.detail});
        }
        sections.push_back({s.showSection(), lines});
    }
    std::vector<Line> system;
    for (const Finding &finding : runner ? runner->systemFindings() : std::vector<Finding>())
        system.push_back({colour(finding.severity), {}, s.finding(finding), finding.detail});
    if (const std::optional<QString> failure = logFailure())
        system.push_back({live.name(), {}, s.logNotWritten(*failure), {}});
    sections.push_back({s.systemSection(), system});

    QStringList signature{QString::number(int(s.lang)), m_copyResult.value_or("-"), QString::number(m_copying)};
    for (const auto &[title, lines] : sections) {
        signature << title;
        for (const Line &line : lines)
            signature << line.dot + line.heading + '|' + line.title + '|' + line.detail;
    }
    if (signature.join('\n') == m_shown)
        return;
    m_shown = signature.join('\n');
    while (QLayoutItem *item = m_rows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const auto &[title, lines] : sections) {
        m_rows->addWidget(heading(title, m_content));
        for (const Line &line : lines)
            m_rows->addWidget(row(line.dot, line.heading, line.title, line.detail));
    }
    m_title->setText(s.preflight());
    m_close->setText(s.close());
    m_content->findChild<QLabel *>("byHand")->setText(s.byHand().toUpper());
    for (const auto &[tick, check] : m_ticks)
        tick->setText(s.manual(check));
    m_copy->setText(s.copyLogs());
    m_copy->setEnabled(!m_copying);
    m_copied->setText(m_copying                 ? s.copyingLogs()
                      : !m_copyResult           ? QString()
                      : m_copyResult->isEmpty() ? s.logsNotCopied()
                                                : s.logsCopied(*m_copyResult));
    m_copied->setStyleSheet(
        QString("color:%1; font-size:13px;").arg(m_copyResult && m_copyResult->isEmpty() ? live.name() : dim.name()));
    place();
}

// The owner brings the folder back from a hardware run; today's file is still being written, which Windows allows.
void PreflightPanel::copyLogs()
{
    if (m_copying)
        return;
    m_copying = true;
    refresh();
    const QString folder = Platform::logsFolder();
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    const QDateTime now = QDateTime::currentDateTime();
    m_copier.start([this, folder, desktop, now] {
        const std::optional<QString> result = Logs::copy(folder, desktop, now);
        logLine(result ? "logs copied to " + *result : "logs: cannot copy " + folder + " to " + desktop);
        QMetaObject::invokeMethod(this, [this, result] { copied(result); }, Qt::QueuedConnection);
    });
}

void PreflightPanel::copied(const std::optional<QString> &folder)
{
    m_copying = false;
    m_copyResult = folder.value_or(QString());
    refresh();
}
