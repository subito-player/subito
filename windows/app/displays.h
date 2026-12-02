#pragma once

#include "displayroles.h"
#include "platform/platform.h"

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QScreen>
#include <QString>
#include <map>
#include <optional>
#include <vector>

class QWindow;
class RenderHub;
class Settings;

// One display as the app sees it.
struct Screen
{
    quint32 id = 0;
    // Manufacturer, model and serial (EDID): what a saved pick names, stable across plugs.
    QString identity;
    QString name;
    QRect geometry;
    bool builtIn = false;
    bool active = true;
    double hz = 0;
};

struct OutputStatus
{
    bool attached = false;
    QString name;
    double hz = 0;
    // The projector shows the control screen.
    bool mirrored = false;

    bool operator==(const OutputStatus &other) const
    {
        return attached == other.attached && name == other.name && hz == other.hz && mirrored == other.mirrored;
    }
};

struct DisplayChoice
{
    quint32 id = 0;
    QString name;
    QString identity;
    bool saved = false;

    bool operator==(const DisplayChoice &other) const
    {
        return id == other.id && name == other.name && identity == other.identity && saved == other.saved;
    }
};

namespace Displays {

// A display showing the same desktop rectangle as an earlier one mirrors it.
std::vector<DisplayInfo> infos(const std::vector<Screen> &screens);
DisplayRoles roles(const std::vector<Screen> &screens, quint32 main, const QString &savedIdentity);
std::vector<DisplayChoice> choices(const std::vector<Screen> &screens, const DisplayRoles &roles,
                                   const QString &savedIdentity);

} // namespace Displays

// The Mac DisplayWatcher on Qt's screens: one source for the control screen, the output and the picker.
class DisplayWatcher : public QObject
{
    Q_OBJECT

public:
    // output and hub may be null when graphics failed; the roles are still worked out.
    DisplayWatcher(QWindow *output, RenderHub *hub, const Platform::OutputStyle &style, const Settings *settings,
                   QObject *parent = nullptr);

    // The output window and its hub, once the engine has started.
    void setOutput(QWindow *output, RenderHub *hub);
    void reattach();
    // False while rehearsal shows the output in a window or not at all: the watcher then only reports.
    void setPlacing(bool places);
    QScreen *controlScreen() const { return m_control; }
    QScreen *outputScreen() const { return m_outputScreen; }
    OutputStatus status() const { return m_status; }
    std::vector<DisplayChoice> choices() const { return m_choices; }
    std::optional<quint32> outputId() const { return m_outputId; }

signals:
    void changed();

private:
    std::vector<Screen> screens();
    QScreen *screen(quint32 id) const;
    void hideOutput(const QString &reason);

    QWindow *m_output;
    RenderHub *m_hub;
    Platform::OutputStyle m_style;
    const Settings *m_settings;
    std::map<QScreen *, quint32> m_ids;
    quint32 m_nextId = 1;
    QPointer<QScreen> m_control;
    QPointer<QScreen> m_outputScreen;
    std::optional<quint32> m_outputId;
    OutputStatus m_status;
    std::vector<DisplayChoice> m_choices;
    bool m_reattachQueued = false;
    bool m_places = true;
};
