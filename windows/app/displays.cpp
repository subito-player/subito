#include "displays.h"

#include "engine/renderhub.h"
#include "log.h"
#include "settings.h"

#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <algorithm>

namespace Displays {

std::vector<DisplayInfo> infos(const std::vector<Screen> &screens)
{
    std::vector<DisplayInfo> list;
    for (const Screen &screen : screens) {
        const auto first = std::find_if(screens.begin(), screens.end(),
                                        [&](const Screen &other) { return other.geometry == screen.geometry; });
        list.push_back(DisplayInfo::make(screen.id, first->id, screen.builtIn, screen.active));
    }
    return list;
}

DisplayRoles roles(const std::vector<Screen> &screens, quint32 main, const QString &savedIdentity)
{
    std::optional<quint32> preferred;
    const auto saved = std::find_if(screens.begin(), screens.end(), [&](const Screen &screen) {
        return !savedIdentity.isEmpty() && screen.identity == savedIdentity;
    });
    if (saved != screens.end())
        preferred = saved->id;
    return DisplayRoles(infos(screens), main, preferred);
}

std::vector<DisplayChoice> choices(const std::vector<Screen> &screens, const DisplayRoles &roles,
                                   const QString &savedIdentity)
{
    std::vector<DisplayChoice> list;
    for (const quint32 id : roles.candidates) {
        const auto screen =
            std::find_if(screens.begin(), screens.end(), [&](const Screen &each) { return each.id == id; });
        if (screen != screens.end())
            list.push_back({id, screen->name, screen->identity, screen->identity == savedIdentity});
    }
    return list;
}

} // namespace Displays

DisplayWatcher::DisplayWatcher(QWindow *output, RenderHub *hub, const Platform::OutputStyle &style,
                               const Settings *settings, QObject *parent)
    : QObject(parent), m_output(output), m_hub(hub), m_style(style), m_settings(settings)
{
    const auto queue = [this] {
        // Removed screens are still listed until their signal returns.
        if (m_reattachQueued)
            return;
        m_reattachQueued = true;
        QTimer::singleShot(0, this, [this] {
            m_reattachQueued = false;
            reattach();
        });
    };
    connect(qApp, &QGuiApplication::screenAdded, this, [this, queue](QScreen *screen) {
        logLine("display added: " + screen->name());
        queue();
    });
    connect(qApp, &QGuiApplication::screenRemoved, this, [this, queue](QScreen *screen) {
        logLine("display removed: " + screen->name());
        m_ids.erase(screen);
        // Before Windows moves the output onto another display: it never lands on the laptop.
        if (screen == m_outputScreen && m_places)
            hideOutput("its display was removed");
        queue();
    });
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, queue);
}

std::vector<Screen> DisplayWatcher::screens()
{
    std::vector<Screen> list;
    for (QScreen *screen : QGuiApplication::screens()) {
        connect(screen, &QScreen::geometryChanged, this, &DisplayWatcher::reattach, Qt::UniqueConnection);
        if (!m_ids.count(screen))
            m_ids[screen] = m_nextId++;
        QString identity = QStringList{screen->manufacturer(), screen->model(), screen->serialNumber()}.join('|');
        if (identity == QLatin1String("||"))
            identity = screen->name();
        const QString name = screen->model().isEmpty() ? screen->name() : screen->model();
        list.push_back({m_ids[screen], identity, name, screen->geometry(), Platform::isBuiltIn(screen), true,
                        screen->refreshRate()});
    }
    return list;
}

void DisplayWatcher::setOutput(QWindow *output, RenderHub *hub)
{
    m_output = output;
    m_hub = hub;
}

QScreen *DisplayWatcher::screen(quint32 id) const
{
    for (const auto &[screen, each] : m_ids) {
        if (each == id)
            return screen;
    }
    return nullptr;
}

void DisplayWatcher::setPlacing(bool places)
{
    if (places == m_places)
        return;
    m_places = places;
    if (places)
        reattach();
}

void DisplayWatcher::hideOutput(const QString &reason)
{
    if (!m_output || !m_output->isVisible())
        return;
    m_output->hide();
    logLine("output: hidden, " + reason);
}

void DisplayWatcher::reattach()
{
    const std::vector<Screen> list = screens();
    QScreen *main = QGuiApplication::primaryScreen();
    if (!main || !m_ids.count(main))
        return;
    const QString saved = m_settings->outputIdentity();
    const DisplayRoles roles = Displays::roles(list, m_ids[main], saved);
    m_control = screen(roles.control);
    m_choices = Displays::choices(list, roles, saved);
    m_outputId = roles.output;
    OutputStatus status;
    QScreen *found = roles.output ? screen(*roles.output) : nullptr;
    if (found) {
        const auto info =
            std::find_if(list.begin(), list.end(), [&](const Screen &each) { return each.id == *roles.output; });
        status = {true, info->name, info->hz, false};
        if (m_output && m_places) {
            Platform::placeOutput(m_output, found, m_style);
            m_hub->setRenderSize(Platform::clientPixels(m_output));
        }
    } else {
        if (m_places)
            hideOutput("no projector");
        // Windows "Duplicate" is one screen to Qt; only the display paths tell.
        status.mirrored = roles.mirror.has_value() || Platform::clonedDisplay();
        status.attached = status.mirrored;
    }
    if (found != m_outputScreen || !(status == m_status))
        logLine(found ? QString("output: %1 (%2 Hz)").arg(status.name).arg(status.hz) : QString("output: missing"));
    m_outputScreen = found;
    m_status = status;
    emit changed();
}
