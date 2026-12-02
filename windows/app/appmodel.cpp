#include "appmodel.h"

#include "log.h"
#include "paths.h"
#include "platform/platform.h"
#include "preflightrunner.h"
#include "statefile.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace {
const char keyMapName[] = "keymap.json";
const char cheatSheetName[] = "cheatsheet.html";

QString chordLabel(const KeyChord &chord, Lang lang)
{
    return chord.label(lang);
}

QString slotText(Slot slot)
{
    return slot == Slot::a ? QStringLiteral("A") : QStringLiteral("B");
}

bool isEngineEvent(const Command &command)
{
    return command.kind == Command::Kind::armedReady || command.kind == Command::Kind::liveEnded;
}

bool isConfirmation(const Notice &notice)
{
    switch (notice.kind) {
    case Notice::Kind::confirmUnmute:
    case Notice::Kind::confirmMode:
    case Notice::Kind::confirmUnlock:
    case Notice::Kind::confirmQuit:
    case Notice::Kind::confirmQuitClick:
        return true;
    default:
        return false;
    }
}

// English, for the log.
QString commandText(const Command &command)
{
    if (command.kind == Command::Kind::armedReady)
        return QString("armedReady %1 %2 %3")
            .arg(slotText(command.slot), paths::fileName(command.file))
            .arg(command.seconds);
    if (command.kind == Command::Kind::liveEnded)
        return "liveEnded " + slotText(command.slot);
    if (command.kind == Command::Kind::requestMode)
        return "requestMode " + modeName(command.mode);
    if (command.kind == Command::Kind::arm)
        return QString("arm %1").arg(command.number);
    return Texts{Lang::en}.action({KeyResult::Kind::command, command});
}

QString coverText(const std::optional<Cover> &cover)
{
    if (!cover)
        return QStringLiteral("none");
    return cover->kind == Cover::Kind::black ? QStringLiteral("black") : QString("logo %1").arg(cover->number);
}

QString effectText(const Effect &effect)
{
    switch (effect.kind) {
    case Effect::Kind::load:
        return QString("load %1 %2").arg(slotText(effect.slot), paths::fileName(effect.file));
    case Effect::Kind::seekTo:
        return QString("seekTo %1 %2").arg(slotText(effect.slot)).arg(effect.time);
    case Effect::Kind::seekBy:
        return QString("seekBy %1 %2").arg(slotText(effect.slot)).arg(effect.time);
    case Effect::Kind::play:
        return "play " + slotText(effect.slot);
    case Effect::Kind::pause:
        return "pause " + slotText(effect.slot);
    case Effect::Kind::show:
        switch (effect.base.kind) {
        case Base::Kind::clip:
            return "show clip " + slotText(effect.base.slot);
        case Base::Kind::logo:
            return QString("show logo %1").arg(effect.base.number);
        case Base::Kind::breakScreen:
            return QStringLiteral("show break");
        case Base::Kind::black:
            break;
        }
        return QStringLiteral("show black");
    case Effect::Kind::setCover:
        return "cover " + coverText(effect.cover);
    case Effect::Kind::setMuted:
        return effect.muted ? QStringLiteral("mute") : QStringLiteral("sound on");
    case Effect::Kind::notice:
        return QStringLiteral("notice");
    case Effect::Kind::quit:
        break;
    }
    return QStringLiteral("quit");
}
} // namespace

AppModel::AppModel(Player *player, Settings *settings, std::function<double()> clock, QObject *parent)
    : QObject(parent), m_player(player), m_settings(settings), m_clock(std::move(clock)), m_lang(settings->lang())
{
    m_pictures.resize(pictureCount);
    loadKeyMap();
    loadDefaultSlots();
    m_player->setDefaultBreakTitle(texts().breakTitle());
    logLine("mode " + modeName(m_state.mode()));
    if (!m_slotsWithoutKeys.empty())
        logLine("keymap: " + Texts{Lang::en, &m_keyMap}.slotsWithoutKeys(m_slotsWithoutKeys));
    refreshPictures();
    m_timer.setInterval(tickMs);
    connect(&m_timer, &QTimer::timeout, this, &AppModel::tick);
    m_advanced.send = [this](const Command &command) {
        m_stressPress = true;
        send(command);
        m_stressPress = false;
    };
    m_advanced.mode = [this] { return m_state.mode(); };
    connect(&m_advanced, &Advanced::changed, this, &AppModel::changed);
    connect(&m_updates, &UpdateChecker::changed, this, &AppModel::changed);
    m_opener = [](const QUrl &url) { return QDesktopServices::openUrl(url); };
}

void AppModel::setPlayer(Player *player)
{
    m_player = player;
    m_player->setDefaultBreakTitle(texts().breakTitle());
    refreshPictures(true);
    emit changed();
}

void AppModel::start()
{
    m_timer.start();
    tick();
}

// The owner edits keymap.json; a broken one, or one with two entries on one Windows key, never takes the keys away.
void AppModel::loadKeyMap()
{
    const QString path = m_settings->file(keyMapName);
    try {
        if (KeyMap::installDefault(path))
            logLine("keymap: default written to " + path);
    } catch (const WriteError &error) {
        logLine("error: cannot write the default keymap " + path + ": " + error.message);
    }
    std::pair<KeyMap, std::optional<KeyMapError>> loaded = KeyMap::load(path);
    if (loaded.second) {
        logLine("error: " + loaded.second->description() + ", using the default keys");
        Problem problem{Problem::Kind::keyMap};
        problem.keyMapError = loaded.second;
        m_problems.push_back(problem);
    } else if (const auto clash = KeyInput::collision(loaded.first)) {
        logLine(QString("error: keymap.json: \"%1\" and \"%2\" are one key on Windows, using the default keys")
                    .arg(clash->first, clash->second));
        Problem problem{Problem::Kind::keyCollision};
        problem.first = clash->first;
        problem.second = clash->second;
        m_problems.push_back(problem);
        loaded.first = KeyMap::standard();
    } else {
        logLine("keymap " + path);
    }
    m_keyMap = loaded.first;
    m_slotsWithoutKeys = m_keyMap.slotsWithoutKeys();
}

// Read only: W3 never writes slots.json, so a broken one stays as the owner left it.
void AppModel::loadDefaultSlots()
{
    const QString path = m_settings->file(SlotSet::fileName);
    const auto [set, error] = SlotSet::load(path);
    if (error) {
        logLine("error: " + error->description() + ", the default set is empty and the file is left alone");
        Problem problem{Problem::Kind::defaultSet};
        problem.showError = error;
        m_problems.push_back(problem);
    } else {
        logLine(
            QString("default set %1: %2 logos, %3 slots").arg(path).arg(set.logos.size()).arg(set.slotEntries.size()));
    }
    m_defaultSlots = set;
}

Texts AppModel::texts() const
{
    return {m_lang, &m_keyMap, m_pictures};
}

std::optional<QString> AppModel::title() const
{
    return m_document ? std::optional(m_document->title()) : std::nullopt;
}

std::optional<Slot> AppModel::liveSlot() const
{
    return m_state.base().kind == Base::Kind::clip ? std::optional(m_state.base().slot) : std::nullopt;
}

std::optional<Clip> AppModel::liveClip() const
{
    const std::optional<int> index = m_state.liveIndex();
    if (!liveSlot() || !index || m_state.cues()[*index].kind != Cue::Kind::clip)
        return std::nullopt;
    return m_state.cues()[*index].clip;
}

std::optional<double> AppModel::duration(const QString &file) const
{
    const auto found = m_durations.find(file);
    if (found == m_durations.end())
        return m_preflight ? m_preflight->duration(file) : std::nullopt;
    return found->second;
}

std::optional<Cue> AppModel::cue(const QString &file) const
{
    for (const Cue &each : m_state.cues()) {
        if (each.kind == Cue::Kind::clip && paths::same(each.url, file))
            return each;
    }
    return std::nullopt;
}

// Held keys never repeat GO or seeks; every other key is taken, so nothing reaches a menu.
bool AppModel::keyPress(const KeyPress &press)
{
    if (press.repeat)
        return true;
    const double receivedAt = m_clock();
    const std::optional<KeyChord> chord = KeyInput::chord(press);
    // The key that stops a stress run does nothing else, so stopping never switches the projector.
    if (m_advanced.stressRunning()) {
        m_advanced.stopStress("key " + (chord ? chord->name() : QString("code %1").arg(press.key)));
        if (chord)
            m_lastKey = LastKey{*chord, {KeyResult::Kind::stressStopped}};
        emit changed();
        return true;
    }
    if (!chord)
        return true;
    // Windows turns Alt+F4 into a close, which asks like Ctrl+Q; taking the key here would stop that.
    if (chord->key == QLatin1String("F4") && chord->modifiers & Modifier::option) {
        m_lastKey = LastKey{*chord, {KeyResult::Kind::command, {Command::Kind::requestQuit}}};
        emit changed();
        return false;
    }
    const std::optional<KeyAction> action = KeyInput::action(m_keyMap, *chord);
    if (action && action->kind == KeyAction::Kind::command) {
        send(action->command, chord, receivedAt);
        return true;
    }
    if (action) {
        m_lastKey = LastKey{*chord, {KeyResult::Kind::advanced}};
        logLine("key " + chord->name() + " -> advanced view");
        m_advanced.toggle();
    } else if (chord->key == QLatin1String("Q") && chord->modifiers == Modifier::control) {
        // Not in the map: the quit key, as the Mac's Cmd+Q menu item.
        send({Command::Kind::requestQuit}, chord, receivedAt);
        return true;
    } else {
        m_lastKey = LastKey{*chord, {KeyResult::Kind::nothing}};
    }
    emit changed();
    return true;
}

void AppModel::send(const Command &command, const std::optional<KeyChord> &chord, std::optional<double> receivedAt)
{
    if (!isEngineEvent(command)) {
        // Keys stop it in keyPress; a click stops it here and still does what it says.
        if (!m_stressPress)
            m_advanced.stopStress("click " + commandText(command));
        m_outputPending.reset();
        m_presentationPending.reset();
        m_editor.cancelPending();
    }
    if (chord) {
        m_lastKey = LastKey{*chord, {KeyResult::Kind::command, command}};
        logLine("key " + chord->name() + " -> " + commandText(command));
    }
    if (ShowState::refusesCover(command, m_state.cover(), m_showable)) {
        // Still a press, so it cancels a pending confirmation as any other key does.
        m_state.cancelPending();
        m_pending.reset();
        const qint64 number = command.cover.number;
        const std::optional<Picture> picture =
            number >= 1 && number <= qint64(m_pictures.size()) ? m_pictures[number - 1] : std::nullopt;
        Notice notice{picture ? Notice::Kind::pictureCannotLoad : Notice::Kind::pictureEmpty};
        notice.picture = number;
        if (picture)
            notice.file = paths::fileName(picture->file.url);
        showNotice(notice);
        emit changed();
        return;
    }
    if (command.kind == Command::Kind::armedReady && std::isfinite(command.seconds))
        m_durations[command.file] = command.seconds;
    std::optional<double> position;
    if (const std::optional<Slot> slot = liveSlot()) {
        if (const std::optional<PlayTime> time = m_player->time(*slot))
            position = time->position;
    }
    run(m_state.handle(command, m_clock(), position), commandText(command), receivedAt);
    if ((m_recoveryNotice || m_recoveries > 0) && m_state.liveIndex()) {
        m_recoveryNotice.reset();
        m_recoveries = 0;
        saveState();
    }
}

void AppModel::run(const Effects &effects, const QString &label, std::optional<double> receivedAt)
{
    const double start = receivedAt.value_or(m_clock());
    for (const Effect &effect : effects) {
        if (effect.kind != Effect::Kind::load)
            continue;
        m_loadErrors.erase(std::remove_if(m_loadErrors.begin(), m_loadErrors.end(),
                                          [&](const LoadError &error) { return paths::same(error.file, effect.file); }),
                           m_loadErrors.end());
    }
    m_player->apply(effects);
    const bool switches = std::any_of(effects.begin(), effects.end(), [](const Effect &effect) {
        return effect.kind == Effect::Kind::show || effect.kind == Effect::Kind::setCover;
    });
    if (switches) {
        const double ms = (m_clock() - start) * 1000;
        QStringList parts;
        for (const Effect &effect : effects)
            parts << effectText(effect);
        logLine(QString("switch %1 -> %2 in %3 ms").arg(label, parts.join(", ")).arg(ms, 0, 'f', 1));
        m_advanced.recordSwitch(ms, std::any_of(effects.begin(), effects.end(), [](const Effect &effect) {
                                    return effect.kind == Effect::Kind::show;
                                }));
    }
    for (const Effect &effect : effects) {
        if (effect.kind == Effect::Kind::notice)
            showNotice(effect.notice);
    }
    syncMode();
    saveState();
    tick();
    if (std::any_of(effects.begin(), effects.end(),
                    [](const Effect &effect) { return effect.kind == Effect::Kind::quit; })) {
        m_editor.commitDrafts();
        m_quitConfirmed = true;
        logLine("quit confirmed");
        emit quit();
    }
}

void AppModel::showNotice(const Notice &notice)
{
    logLine("notice: " + Texts{Lang::en, &m_keyMap, m_pictures}.notice(notice));
    m_notice = notice;
    m_noticeAt = m_clock();
}

void AppModel::tick()
{
    const double now = m_clock();
    const std::optional<Slot> live = liveSlot();
    const std::optional<Slot> armed = m_state.armedSlot();
    m_liveTime = live ? m_player->time(*live) : std::nullopt;
    m_armedTime = armed ? m_player->time(*armed) : std::nullopt;
    m_pending = m_state.activePending(now);
    if (m_notice && now - m_noticeAt >= noticeSeconds)
        m_notice.reset();
    if (m_outputPending && now >= m_outputPendingUntil)
        m_outputPending.reset();
    if (m_presentationPending && now >= m_presentationPendingUntil)
        m_presentationPending.reset();
    m_editor.tick(now);
    const Base &base = m_state.base();
    m_breakCountdown =
        base.kind == Base::Kind::breakScreen ? ::breakCountdown(base.item, base.startedAt, now) : std::nullopt;
    if (now - m_stateSavedAt >= 1)
        saveState();
    emit changed();
}

void AppModel::requestQuitFromSystem(const QString &reason)
{
    m_advanced.stopStress(reason);
    logLine("quit requested by " + reason + ", treated as requestQuit");
    send({Command::Kind::requestQuit});
}

bool AppModel::allowsSessionEnd() const
{
    logLine(m_quitConfirmed ? "logout or shutdown: the quit is confirmed, let through"
                            : "logout or shutdown refused: only Ctrl+Q, Alt+F4 or the close button quit");
    return m_quitConfirmed;
}

// Confirm-type clicks stop a stress run first, or its next random key would cancel the confirmation.
void AppModel::confirmQuitByClick()
{
    m_advanced.stopStress("quit click");
    send({Command::Kind::confirmQuitByClick});
}

void AppModel::requestMode(Mode mode)
{
    m_advanced.stopStress("mode click");
    m_editor.commitDrafts();
    send(Command::requestMode(mode));
}

// Edit mode selects; without a numpad the click is the only way to show a slot, so the status line says so.
void AppModel::clickPicture(int number)
{
    m_advanced.stopStress("picture click");
    if (!m_editor.clickPicture(number))
        send(Command::toggleCover(Cover::logo(number)));
}

void AppModel::armIndex(int index)
{
    send(Command::arm(index));
}

void AppModel::parkAt(double seconds)
{
    send(Command::parkArmedAt(seconds));
}

void AppModel::setLang(Lang lang)
{
    if (lang == m_lang)
        return;
    m_lang = lang;
    m_settings->setLang(lang);
    m_player->setDefaultBreakTitle(texts().breakTitle());
    logLine(lang == Lang::en ? "language en" : "language hu");
    emit languageChanged();
    emit changed();
}

void AppModel::setFocusLost(bool lost)
{
    if (lost == m_focusLost)
        return;
    m_focusLost = lost;
    logLine(lost ? "keys NOT reaching the app (focus lost)" : "keys reach the app again");
    emit changed();
}

void AppModel::setFilePickerOpen(bool open)
{
    if (open)
        m_advanced.stopStress("file picker");
    m_filePickerOpen = open;
    emit changed();
}

// Compared by what settings.json names, so Automatic still clears a pick whose display is unplugged.
void AppModel::pickOutput(const OutputChoice &choice)
{
    m_advanced.stopStress("output picker click");
    if (m_state.mode() != Mode::rehearsal)
        return;
    QString identity;
    if (choice.display) {
        const auto picked = std::find_if(m_displays.begin(), m_displays.end(),
                                         [&](const auto &each) { return each.id == *choice.display; });
        if (picked == m_displays.end())
            return;
        identity = picked->identity;
    }
    if (identity == m_settings->outputIdentity())
        return;
    m_presentationPending.reset();
    const double now = m_clock();
    if (!(m_outputPending == choice) || !(now < m_outputPendingUntil)) {
        m_outputPending = choice;
        m_outputPendingUntil = now + ShowState::confirmWindow;
        emit changed();
        return;
    }
    m_outputPending.reset();
    logLine("output display picked: " + (identity.isEmpty() ? QStringLiteral("automatic") : identity));
    m_settings->setOutputIdentity(identity);
    emit outputPicked();
    emit changed();
}

bool AppModel::open(const QString &path)
{
    // Against the show they were typed for, before it goes.
    m_editor.commitDrafts();
    removeProblems(Problem::Kind::show);
    const QString full = paths::clean(paths::internal(QFileInfo(paths::internal(path)).absoluteFilePath()));
    Problem problem{Problem::Kind::show, paths::fileName(full)};
    try {
        ShowDocument document = ShowDocument::load(full);
        m_document = std::move(document);
        // slots.json belongs to no show, so its failed save outlives an Open.
        m_problems.erase(std::remove_if(m_problems.begin(), m_problems.end(),
                                        [](const Problem &problem) {
                                            return problem.kind == Problem::Kind::save &&
                                                   problem.file != SlotSet::fileName;
                                        }),
                         m_problems.end());
        m_recoveryNotice.reset();
        m_editor.reset();
        m_loadErrors.clear();
        refreshPictures(true);
        logLine("open " + m_document->url());
        run(m_state.replaceCues(m_document->cues()), "open");
        if (m_preflight)
            m_preflight->forget();
        checkShow();
        return true;
    } catch (const ShowError &error) {
        logLine("error: " + error.description());
        problem.showError = error;
    } catch (const WriteError &error) {
        logLine("error: " + full + ": " + error.message);
    }
    m_problems.push_back(problem);
    emit changed();
    return false;
}

void AppModel::replaceCues(std::vector<Cue> cues)
{
    run(m_state.replaceCues(std::move(cues)), "open");
}

void AppModel::restoreMode(Mode mode)
{
    m_state.restoreMode(mode);
    m_appliedMode = mode;
    logLine("mode " + modeName(mode));
    emit changed();
}

void AppModel::armedReady(Slot slot, const QString &file, double duration)
{
    send(Command::armedReady(slot, file, duration));
}

void AppModel::liveEnded(Slot slot)
{
    send(Command::liveEnded(slot));
}

void AppModel::loadFailed(const QString &file, LoadFailure failure)
{
    m_loadErrors.erase(std::remove_if(m_loadErrors.begin(), m_loadErrors.end(),
                                      [&](const LoadError &error) { return paths::same(error.file, file); }),
                       m_loadErrors.end());
    m_loadErrors.push_back({file, failure});
    emit changed();
}

void AppModel::loopFailed()
{
    refreshShowable();
    checkShow();
    emit changed();
}

void AppModel::outputChanged(const OutputStatus &status, const std::vector<DisplayChoice> &displays,
                             std::optional<quint32> outputDisplay)
{
    m_output = status;
    m_displays = displays;
    m_outputDisplay = outputDisplay;
    checkSystem();
    emit changed();
}

void AppModel::setAudioDevice(const QString &device)
{
    m_audioDevice = device;
    checkSystem();
    emit changed();
}

void AppModel::graphicsFailed(const QString &reason)
{
    Problem problem{Problem::Kind::graphics};
    problem.first = reason;
    m_problems.push_back(problem);
    emit changed();
}

// Pending confirmations outrank the no-projector banner because they last only 3 s.
std::optional<Banner> AppModel::banner() const
{
    if (m_focusLost)
        return Banner{Banner::Kind::focusLost};
    // The concert quit's last step is a click, so nothing may hide its target.
    if (m_pending && m_pending->kind == Notice::Kind::confirmQuitClick)
        return Banner{Banner::Kind::confirm, {}, *m_pending};
    if (m_filePickerOpen)
        return Banner{Banner::Kind::filePicker};
    if (m_editor.typing())
        return Banner{Banner::Kind::typing};
    if (m_outputPending)
        return Banner{Banner::Kind::confirmOutput, *m_outputPending};
    if (m_presentationPending) {
        Banner shown{Banner::Kind::confirmPresentation};
        shown.presentation = *m_presentationPending;
        return shown;
    }
    if (const std::optional<Place> &place = m_editor.deletePending()) {
        Banner shown{Banner::Kind::confirmDelete};
        shown.place = *place;
        return shown;
    }
    if (const std::optional<int> picture = m_editor.emptyPending()) {
        Banner shown{Banner::Kind::confirmEmpty};
        shown.picture = *picture;
        return shown;
    }
    if (m_pending)
        return Banner{Banner::Kind::confirm, {}, *m_pending};
    if (m_output && !m_output->attached)
        return Banner{Banner::Kind::noProjector};
    return std::nullopt;
}

// Errors first, then warnings; "all good" only when nothing at all is off.
std::vector<StatusPart> AppModel::status() const
{
    const Texts s = texts();
    using Tone = StatusPart::Tone;
    // A confirmation goes stale with its window, so it shows here only while the banner hides it.
    if (m_notice) {
        const std::optional<Banner> shown = banner();
        const bool onBanner = shown && shown->kind == Banner::Kind::confirm && shown->notice == *m_notice;
        if (!isConfirmation(*m_notice))
            return {{s.notice(*m_notice), Tone::warn}};
        if (m_notice->kind != Notice::Kind::confirmQuitClick && m_pending == m_notice && !onBanner)
            return {{s.notice(*m_notice), Tone::warn}};
    }
    if (const std::optional<EditNotice> &notice = m_editor.notice())
        return {{s.editNotice(*notice), Tone::warn}};
    const auto cueName = [&](const QString &file) {
        const std::optional<Cue> found = cue(file);
        return found ? s.title(*found) : paths::fileName(file);
    };
    std::vector<StatusPart> parts;
    if (m_recoveryNotice) {
        const std::vector<Cue> &cues = m_state.cues();
        const std::optional<int> index = m_recoveryNotice->index;
        const bool listed = index && *index >= 0 && *index < int(cues.size());
        parts.push_back(
            {m_recoveryNotice->kind == RecoveryNotice::Kind::skipped
                 ? s.recoverySkipped()
                 : s.recovered(listed ? std::optional(cues[*index]) : std::nullopt, m_recoveryNotice->position),
             Tone::warn});
    }
    for (const Problem &problem : m_problems)
        parts.push_back({s.problem(problem), Tone::error});
    for (const LoadError &error : m_loadErrors) {
        if (!error.warning())
            parts.push_back({s.cannotPlay(cueName(error.file), s.loadFailure(error.failure)), Tone::error});
    }
    int warnings = 0;
    if (m_preflight) {
        // Clips the engine already reported stay out of the count, so one bad file is not announced twice.
        int blocked = 0;
        for (const int index : blockedCues()) {
            const Cue &cue = m_state.cues()[index];
            blocked += std::none_of(m_loadErrors.begin(), m_loadErrors.end(), [&](const LoadError &error) {
                return !error.warning() && paths::same(error.file, cue.url);
            });
        }
        if (blocked > 0)
            parts.push_back({s.clipsCannotPlay(blocked), Tone::error});
        // A missing projector has its own part below.
        for (const Finding &finding : m_preflight->systemFindings()) {
            if (finding.severity == Severity::block && finding.kind != Finding::Kind::projector)
                parts.push_back({s.finding(finding), Tone::error});
            warnings += finding.severity == Severity::warn;
        }
        for (const Finding &finding : m_preflight->showFindings())
            warnings += finding.severity == Severity::warn;
    }
    if (const QString notice = s.presentationNotice(effectivePresentation()); !notice.isEmpty())
        parts.push_back({notice, Tone::warn});
    for (const LoadError &error : m_loadErrors) {
        if (error.warning())
            parts.push_back({s.pictureUnconfirmed(cueName(error.file)), Tone::warn});
    }
    if (!m_slotsWithoutKeys.empty())
        parts.push_back({s.slotsWithoutKeys(m_slotsWithoutKeys), Tone::warn});
    if (warnings > 0)
        parts.push_back({s.warnings(warnings), Tone::warn});
    if (m_output && !m_output->attached)
        parts.push_back({s.noProjectorStatus(), Tone::error});
    const bool showFailed = std::any_of(m_problems.begin(), m_problems.end(),
                                        [](const Problem &problem) { return problem.kind == Problem::Kind::show; });
    if (!m_document && !showFailed)
        parts.push_back({s.noShow(), Tone::warn});
    if (m_preflight && m_preflight->checking())
        parts.push_back({s.checking(), Tone::dim});
    if (parts.empty())
        parts.push_back({s.allGood(), Tone::ok});
    return parts;
}

// Every show change lands here, so the engine and the cover refusals agree; retry: Open decodes again.
void AppModel::refreshPictures(bool retry)
{
    std::optional<QString> url;
    if (m_document)
        url = m_document->url();
    std::vector<std::optional<Picture>> merged =
        Pictures::merge(m_defaultSlots, m_document ? m_document->concert() : std::nullopt, url);
    const auto files = [](const std::vector<std::optional<Picture>> &list) {
        std::vector<std::optional<LogoFile>> result;
        for (const std::optional<Picture> &picture : list)
            result.push_back(picture ? std::optional(picture->file) : std::nullopt);
        return result;
    };
    const bool changed = files(merged) != files(m_pictures);
    m_pictures = std::move(merged);
    if (changed || retry)
        m_player->setPictures(files(m_pictures));
    refreshShowable();
}

void AppModel::refreshShowable()
{
    m_showable.clear();
    for (int number = 1; number <= int(m_pictures.size()); ++number) {
        if (m_pictures[number - 1] && m_player->showable(number))
            m_showable.insert(number);
    }
}

void AppModel::syncMode()
{
    if (m_state.mode() != m_appliedMode) {
        m_appliedMode = m_state.mode();
        m_advanced.stopStress("mode changed");
        logLine("mode " + modeName(m_appliedMode));
        if (m_appliedMode == Mode::concert) {
            m_presentation = OutputPresentation::fullscreen;
            m_updates.cancel();
        }
        applyPresentation("mode " + modeName(m_appliedMode));
    }
    m_editor.sync();
}

void AppModel::removeProblems(Problem::Kind kind)
{
    m_problems.erase(std::remove_if(m_problems.begin(), m_problems.end(),
                                    [&](const Problem &problem) { return problem.kind == kind; }),
                     m_problems.end());
}

// --- Preflight, crash recovery and the output view (W4) ---

void AppModel::setPreflight(PreflightRunner *runner)
{
    m_preflight = runner;
    connect(runner, &PreflightRunner::changed, this, &AppModel::changed);
}

void AppModel::launch(const LaunchPlan &plan, qint64 recoveries)
{
    m_recoveries = recoveries;
    if (plan.kind != LaunchPlan::Kind::empty)
        m_launchPath = plan.show;
    if (plan.kind == LaunchPlan::Kind::open) {
        open(plan.show);
    } else if (plan.kind == LaunchPlan::Kind::skipRecovery && open(plan.show)) {
        m_state.restoreMode(plan.mode);
        m_recoveryNotice = RecoveryNotice{RecoveryNotice::Kind::skipped};
        logLine(QString("recovery skipped after %1 recovered launches crashed: %2, mode %3")
                    .arg(m_recoveries)
                    .arg(plan.show, modeName(plan.mode)));
    } else if (plan.kind == LaunchPlan::Kind::recover && open(plan.show)) {
        m_state.restoreMode(plan.mode);
        std::optional<int> armed;
        if (plan.armIndex && *plan.armIndex >= 0 && *plan.armIndex < qint64(m_state.cues().size()))
            armed = int(*plan.armIndex);
        m_recoveryNotice = RecoveryNotice{RecoveryNotice::Kind::recovered, armed, plan.at};
        logLine(QString("recovered %1: mode %2, arming %3 at %4")
                    .arg(plan.show, modeName(plan.mode), armed ? QString::number(*armed) : QStringLiteral("nothing"))
                    .arg(plan.at));
        if (armed) {
            const double now = m_clock();
            Effects effects = m_state.handle(Command::arm(*armed), now);
            const Effects park = m_state.handle(Command::parkArmedAt(plan.at), now);
            effects.insert(effects.end(), park.begin(), park.end());
            run(effects, "recover");
        }
    }
    // Without a show the default set still covers, so its loops get probed too.
    if (!m_document)
        checkShow();
    checkSystem();
    saveState();
    emit changed();
}

void AppModel::saveState(bool cleanExit)
{
    m_stateSavedAt = m_clock();
    if (!m_stateFile || (!m_document && m_launchPath))
        return;
    std::optional<qint64> liveIndex;
    if (const std::optional<int> index = m_state.liveIndex())
        liveIndex = *index;
    std::optional<double> position;
    if (const std::optional<Slot> slot = liveSlot(); slot && liveIndex) {
        if (const std::optional<PlayTime> time = m_player->time(*slot))
            position = time->position;
    }
    // Before the first GO after a recovery, the operator's latest park is what a second crash brings back.
    if (!liveIndex && m_recoveryNotice && m_recoveryNotice->index) {
        if (const std::optional<int> armed = m_state.armedIndex())
            liveIndex = *armed;
        position = m_state.armedAt();
    }
    RecoveryState snapshot;
    if (m_document)
        snapshot.showPath = m_document->url();
    snapshot.mode = m_state.mode();
    snapshot.liveIndex = liveIndex;
    snapshot.livePosition = position;
    snapshot.cover = m_state.cover();
    snapshot.cleanExit = cleanExit;
    snapshot.recoveries = cleanExit ? 0 : m_recoveries;
    snapshot.savedAt = QDateTime::currentDateTimeUtc();
    if (cleanExit)
        m_stateFile->saveNow(snapshot);
    else
        m_stateFile->save(snapshot);
}

void AppModel::checkSystem()
{
    if (m_preflight)
        m_preflight->checkSystem(m_output);
}

void AppModel::checkAgain()
{
    checkShow();
    checkSystem();
}

std::set<int> AppModel::blockedCues() const
{
    std::set<int> cues;
    if (!m_preflight)
        return cues;
    for (const int index : m_preflight->blockedCues()) {
        if (index >= 0 && index < int(m_state.cues().size()))
            cues.insert(index);
    }
    return cues;
}

void AppModel::pickPresentation(OutputPresentation presentation)
{
    m_advanced.stopStress("view click");
    if (m_state.mode() != Mode::rehearsal || presentation == m_presentation)
        return;
    m_outputPending.reset();
    const double now = m_clock();
    if (m_presentationPending != presentation || !(now < m_presentationPendingUntil)) {
        m_presentationPending = presentation;
        m_presentationPendingUntil = now + ShowState::confirmWindow;
        emit changed();
        return;
    }
    m_presentationPending.reset();
    m_presentation = presentation;
    applyPresentation("picked");
    emit changed();
}

void AppModel::forgetProbe(int number)
{
    if (number < 1 || number > int(m_pictures.size()) || !m_pictures[number - 1])
        return;
    const QString url = m_pictures[number - 1]->file.url;
    if (m_preflight)
        m_preflight->forget(url);
    m_durations.erase(url);
}

void AppModel::applyPresentation(const QString &reason)
{
    const OutputPresentation effective = effectivePresentation();
    if (effective == m_appliedPresentation)
        return;
    static const char *const names[] = {"fullscreen", "window", "off"};
    logLine(QString("output presentation %1 -> %2 (%3)")
                .arg(names[int(m_appliedPresentation)], names[int(effective)], reason));
    m_appliedPresentation = effective;
    emit presentationChanged(effective);
}

// Every show, picture or loop change lands here, so the cue list's red dots follow what the engine can play.
void AppModel::checkShow()
{
    if (m_preflight)
        m_preflight->checkShow(m_state.cues(), m_pictures, [this](int number) { return m_showable.count(number) > 0; });
}

// --- The key list, the Advanced view and updates (W6) ---

std::vector<CheatSheet::Section> AppModel::keySections() const
{
    return CheatSheet::sections(m_keyMap, m_lang, chordLabel);
}

QString AppModel::cheatSheetHtml() const
{
    return CheatSheet::html(m_keyMap, m_lang, chordLabel);
}

// Written again on every click from the loaded map, so a remapped key always prints as it works.
void AppModel::openCheatSheet()
{
    m_advanced.stopStress("cheat sheet click");
    if (m_state.mode() != Mode::rehearsal)
        return;
    const QString path = m_settings->file(cheatSheetName);
    m_problems.erase(std::remove_if(m_problems.begin(), m_problems.end(),
                                    [](const Problem &problem) {
                                        return problem.kind == Problem::Kind::save && problem.file == cheatSheetName;
                                    }),
                     m_problems.end());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(cheatSheetHtml().toUtf8()) < 0 || !file.commit()) {
        logLine("error: cannot write " + path + ": " + file.errorString());
        Problem problem{Problem::Kind::save, cheatSheetName};
        problem.first = file.errorString();
        m_problems.push_back(problem);
        emit changed();
        return;
    }
    logLine("cheat sheet written: " + path);
    if (!m_opener(QUrl::fromLocalFile(path)))
        logLine("error: no app opened " + path);
    emit changed();
}

void AppModel::revealKeyMap()
{
    m_advanced.stopStress("key map click");
    if (m_state.mode() != Mode::rehearsal)
        return;
    const QString path = m_settings->file(keyMapName);
    if (!Platform::reveal(path))
        logLine("error: cannot show " + path + " in Explorer");
}

void AppModel::checkForUpdates()
{
    if (m_state.mode() != Mode::rehearsal)
        return;
    m_updates.check();
}

std::optional<std::pair<AppVersion, QString>> AppModel::availableUpdate() const
{
    if (m_state.mode() != Mode::rehearsal || !m_updates.result())
        return std::nullopt;
    const auto *verdict = std::get_if<Update::Verdict>(&*m_updates.result());
    return verdict ? *verdict : std::nullopt;
}

// Only ever an https link from GitHub's answer; the browser downloads it, the app never does.
void AppModel::openUpdate()
{
    const std::optional<std::pair<AppVersion, QString>> update = availableUpdate();
    if (!update)
        return;
    const QUrl url(update->second);
    if (url.scheme() != QLatin1String("https"))
        return;
    logLine("update: opening " + update->second);
    m_opener(url);
}
