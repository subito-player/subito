#include "drill.h"

#include "log.h"

#include <algorithm>
#include <cstring>

namespace {
const char *const flashSteps[] = {"alt-tab", "win-key", "notification", "volume"};

QString spread(QVector<double> values)
{
    if (values.isEmpty())
        return "none";
    std::sort(values.begin(), values.end());
    return QString("min %1, median %2, max %3 ms")
        .arg(values.first(), 0, 'f', 1)
        .arg(values.at(values.size() / 2), 0, 'f', 1)
        .arg(values.last(), 0, 'f', 1);
}
} // namespace

void DrillMetrics::addInterval(double ms)
{
    const double limits[] = {17, 34, 50, 67, 100};
    const auto bucket = std::lower_bound(std::begin(limits), std::end(limits), ms) - std::begin(limits);
    ++intervals[bucket];
}

QString DrillMetrics::summary(int blockedNow) const
{
    return QString("GO %1: swap %2, first frame %3; frames <=17 ms %4, <=34 %5, <=50 %6, <=67 %7, <=100 %8, "
                   "longer %9; dropped %10; blocked moves %11; covered %12; hidden %13, restored %14; longest tick "
                   "gap %15 s; keys %16")
        .arg(swaps.size())
        .arg(spread(swaps), spread(firstFrames))
        .arg(intervals[0])
        .arg(intervals[1])
        .arg(intervals[2])
        .arg(intervals[3])
        .arg(intervals[4])
        .arg(intervals[5])
        .arg(dropped)
        .arg(blockedNow - blockedAtStart)
        .arg(covered)
        .arg(hidden)
        .arg(restored.isEmpty() ? QString("none") : restored.join(", "))
        .arg(longestGap, 0, 'f', 1)
        .arg(keys);
}

const QVector<DrillStep> &Drill::steps()
{
    static const QVector<DrillStep> list = {
        {"fill", "A kép kitölti a tévét", "Picture fills the TV",
         "Csatlakoztasd a tévét (Win+P: Kiterjesztés). Nyomj Entert: az első klip megy a tévén. Kitölti a kép az "
         "egész tévét, sehol nem látszik asztal, tálca vagy rés a széleken? Ha nem: válaszolj N-nel, lépj ki kétszer "
         "Ctrl+Q-val, írd az options.txt fájlba a scaling=0 sort, és indítsd újra.",
         "Connect the TV (Win+P: Extend). Press Enter: the first clip plays on the TV. Does the picture fill the "
         "whole TV, with no desktop, taskbar or gap at any edge? If not: answer N, quit with Ctrl+Q twice, put the "
         "line scaling=0 into options.txt and start again."},
        {"go30", "30 GO", "30 GOs",
         "Nyomj Entert 30-szor, nagyjából másodpercenként (a számláló lent). Minden GO egyenesen a következő képre "
         "váltott: nem villant fekete, nem jött vissza régi kép, nem akadt meg?",
         "Press Enter 30 times, about one second apart (the count is below). Did every GO go straight to the next "
         "picture: no black flash, no old frame, no stutter?"},
        {"alt-tab", "Alt+Tab", "Alt+Tab",
         "Amíg megy egy klip, nyomj Alt+Tabot, válassz egy másik ablakot, aztán kattints vissza ebbe az ablakba. "
         "Tiszta maradt a tévé képe: nem villant, nem került rá semmi?",
         "While a clip plays, press Alt+Tab and pick another window, then click back into this window. Did the TV "
         "picture stay clean: no flash, nothing on top of it?"},
        {"win-key", "Windows-billentyű", "Windows key",
         "Amíg megy egy klip, nyomd meg a Windows-billentyűt, aztán az Esc-et, majd kattints vissza ebbe az "
         "ablakba. Tiszta maradt a tévé képe?",
         "While a clip plays, press the Windows key, then Esc, then click back into this window. Did the TV picture "
         "stay clean?"},
        {"notification", "Értesítés", "Notification",
         "Amíg megy egy klip, húzd ki vagy dugd be a töltőt, hogy a Windows értesítést mutasson. Tiszta maradt a "
         "tévé képe?",
         "While a clip plays, plug or unplug the charger so that Windows shows a notification. Did the TV picture "
         "stay clean?"},
        {"volume", "Hangerő", "Volume keys",
         "Amíg megy egy klip, nyomd a hangerő fel és le gombját. Tiszta maradt a tévé képe?",
         "While a clip plays, press the volume keys up and down. Did the TV picture stay clean?"},
        {"border", "Újra, kerettel", "Again, with a border",
         "A tévé képének most vékony kerete van. Ismételd meg: Alt+Tab, Windows-billentyű, töltő, hangerő. Most "
         "tiszta maradt a tévé képe?",
         "The TV picture now has a thin border. Repeat Alt+Tab, the Windows key, the charger and the volume keys. "
         "Did the TV picture stay clean this time?"},
        {"covers", "Fekete és logók", "Black and logos",
         "Amíg megy egy klip: B, azonnal fekete; újra B, visszajön a klip. L, a logó fél másodperc alatt beúszik; "
         "újra L, kiúszik. Shift+L, a mozgó logó az elejéről úszik be; újra Shift+L, kiúszik. Mindez így történt?",
         "While a clip plays: B, black at once; B again, the clip is back. L, the logo fades in over half a second; "
         "L again, it fades out. Shift+L, the moving logo fades in from its start; Shift+L again, it fades out. Did "
         "all of it look like that?"},
        {"unplug", "Kihúzás és visszadugás", "Unplug and plug back",
         "Amíg megy egy klip, húzd ki a tévé HDMI-kábelét, várj 5 másodpercet, dugd vissza. A kép egyszer sem "
         "jelent meg a laptop képernyőjén, és visszajött a tévére, még mindig megy?",
         "While a clip plays, pull the TV's HDMI cable, wait 5 seconds, plug it back in. The picture never showed "
         "up on the laptop screen, and it came back on the TV, still playing?"},
        {"cursor", "Egér", "Mouse", "Húzd az egeret a tévé felé. Megáll a mutató a laptop képernyőjének szélén?",
         "Move the mouse towards the TV. Does the pointer stop at the edge of the laptop screen?"},
        {"idle", "15 perc érintés nélkül", "15 minutes idle",
         "Nyomj Entert, hogy menjen egy klip, aztán 15 percig ne nyúlj a laptophoz (az idő lent). Bekapcsolva "
         "maradt a laptop képernyője és a tévé, nem aludt el, nem jött képernyővédő?",
         "Press Enter to start a clip, then do not touch the laptop for 15 minutes (time below). Did the laptop "
         "screen and the TV stay on, with no sleep and no screen saver?"},
        {"keys", "Minden gomb", "Every key",
         "Nyomd meg egyszer a billentyűzet minden gombját (a Windows-billentyűt ne), aztán, ha van, a "
         "számbillentyűzet minden gombját bekapcsolt NumLockkal, majd kikapcsolttal is. Minden lenyomás megjelenik "
         "lent. Minden gomb megjelent?",
         "Press every key of the keyboard once (not the Windows key), then, if there is one, every numpad key with "
         "NumLock on, then again with NumLock off. Each press shows below. Did every key show up?"},
        {"numbers", "Adatok", "Numbers",
         "Nézd meg a lenti sorokat: tévé neve, frissítési frekvenciák, tápellátás, hangeszköz. Rendben vannak?",
         "Check the lines below: TV name, refresh rates, power and sound device. Do they look right?"},
    };
    return list;
}

QString Drill::list()
{
    QString text;
    for (int i = 0; i < steps().size(); ++i) {
        const DrillStep &step = steps().at(i);
        text += QString("%1. %2: %3 | %4\n")
                    .arg(i + 1)
                    .arg(step.id, QString::fromUtf8(step.titleEnglish), QString::fromUtf8(step.titleHungarian));
    }
    return text;
}

bool Drill::is(const char *id) const
{
    return !done() && std::strcmp(step().id, id) == 0;
}

void Drill::answer(bool yes, const QString &numbers)
{
    if (done())
        return;
    const DrillStep &current = step();
    logLine(
        QString("drill %1/%2 %3: %4; %5").arg(number()).arg(steps().size()).arg(current.id, yes ? "Y" : "N", numbers));
    if (!yes && std::find_if(std::begin(flashSteps), std::end(flashSteps),
                             [&](const char *id) { return std::strcmp(id, current.id) == 0; }) != std::end(flashSteps))
        m_flashes << current.id;
    ++m_index;
    if (is("border") && m_flashes.isEmpty()) {
        logLine(QString("drill %1/%2 border: skipped, no flash seen").arg(number()).arg(steps().size()));
        ++m_index;
    }
    if (done())
        logLine("drill: done");
}
