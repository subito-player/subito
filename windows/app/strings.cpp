#include "strings.h"

namespace {
struct Pair
{
    const char *hungarian;
    const char *english;
};

bool useEnglish = false;

// Same order as Strings::Id.
const Pair table[] = {
    {"SUBITO WINDOWS-TESZT", "SUBITO WINDOWS TEST"},
    {"Enter GO   Fel/Le NEXT   Szóköz lejátszás/szünet   Bal/Jobb 5 mp ugrás (Shift: 30 mp)   Alt+Bal/Jobb "
     "NEXT parkolása   Home elejére   B fekete   L 1. logó   Shift+L 2. logó   Ctrl+Q kétszer: kilépés",
     "Enter GO   Up/Down NEXT   Space play/pause   Left/Right seek 5 s (Shift: 30 s)   Alt+Left/Right park NEXT   "
     "Home restart   B black   L logo 1   Shift+L logo 2   Ctrl+Q twice: quit"},
    {"Tévé:", "TV:"},
    {"Gombok:", "Keys:"},
    {"Takarás:", "Cover:"},
    {"Utolsó gomb:", "Last key:"},
    {"Utolsó GO:", "Last GO:"},
    {"Állapot:", "Status:"},
    {"Grafika:", "Graphics:"},
    {"Napló:", "Log:"},
    {"NINCS, a kimenet rejtve (Win+P: Kiterjesztés)", "MISSING, the output is hidden (Win+P: Extend)"},
    {"rajta van: %1", "covered by %1"},
    {"az appba mennek", "reaching the app"},
    {"NEM AZ APPBA MENNEK: kattints ebbe az ablakba", "NOT REACHING THE APP: click this window"},
    {"nincs", "none"},
    {"FEKETE", "BLACK"},
    {"%1. LOGÓ", "LOGO %1"},
    {"GO elutasítva: nincs NEXT", "GO refused: nothing is NEXT"},
    {"GO elutasítva: a NEXT még nem kész", "GO refused: NEXT has no frame ready yet"},
    {"GO elutasítva: a NEXT nem játszható, lásd a naplót", "GO refused: NEXT cannot play, see the log"},
    {"Megy: %1", "Playing %1"},
    {"Kilépés: nyomd meg újra 3 mp-en belül", "Press again within 3 s to quit"},
    {"A(z) %1. logó üres, vagy nem tölthető be", "Logo %1 is empty or cannot load"},
    {"A mozgó logó nem játszható: %1", "The moving logo cannot play: %1"},
    {"A parkolás nem igazolt (%1), a GO engedélyezve", "Park not confirmed (%1), GO allowed"},
    {"Nincs klip: %1", "No clips in %1"},
    {"Klipek innen: %1", "Clips from %1"},
    {"megy", "playing"},
    {"szünetel", "paused"},
    {"véget ért, az utolsó kocka áll", "ended, last frame held"},
    {"kész", "ready"},
    {"töltődik, a GO vár", "loading, GO waits"},
    {"NEM JÁTSZHATÓ, lásd a naplót", "CANNOT PLAY, see the log"},
    {"A grafika nem indult: %1. A kimenet nem működik.", "Graphics failed: %1. The output stays off."},
    {"a napló nem írható az exe mellé", "cannot write the log next to the exe"},
    {"%1/%2. TESZT: %3", "TEST %1 OF %2: %3"},
    {"Y = igen   N = nem", "Y = yes   N = no"},
    {"Ctrl+Y = igen   Ctrl+N = nem (itt az Y és az N is tesztelendő gomb)",
     "Ctrl+Y = yes   Ctrl+N = no (here Y and N are keys to test)"},
    {"A teszt kész. Utolsó ellenőrzés, a kényszerített leállítás: egy második cmd ablakban itt írd be: taskkill /F "
     "/IM Subito.exe, próbáld az egeret a tévére húzni, aztán indítsd el újra: Subito.exe --drill, és lépj ki "
     "kétszer Ctrl+Q-val. Hozd el a mappából a Subito.log fájlt.",
     "Test done. Last check, the forced stop: in a second cmd window here type taskkill /F /IM Subito.exe, try to "
     "move the mouse onto the TV, then start Subito.exe --drill once more and quit it with Ctrl+Q twice. Bring back "
     "the Subito.log file from this folder."},
    {"Eddigi GO-k: %1 / 30", "GOs so far: %1 of 30"},
    {"Hátralévő idő: %1", "Time left: %1"},
    {"Lenyomott gombok: %1", "Keys pressed: %1"},
    {"Tévé neve:", "TV name:"},
    {"Frissítés:", "Refresh rates:"},
    {"Tápellátás:", "Power:"},
    {"Hangeszköz:", "Sound device:"},
    {"Kimeneti ablak:", "Output window:"},
};
static_assert(sizeof table / sizeof table[0] == Strings::Count, "one pair per Strings::Id");
} // namespace

namespace Strings {
void setEnglish(bool english)
{
    useEnglish = english;
}

bool english()
{
    return useEnglish;
}

QString get(Id id)
{
    return pick(table[id].hungarian, table[id].english);
}

QString logText(Id id)
{
    return QString::fromUtf8(table[id].english);
}

QString pick(const char *hungarian, const char *english)
{
    return QString::fromUtf8(useEnglish ? english : hungarian);
}
} // namespace Strings
