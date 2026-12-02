# Hungarian proofreading, Windows app

Every Hungarian string of the Windows app (`windows/app/strings.h`, `windows/app/strings.cpp`) that the Mac app
(`Sources/CueApp/Strings.swift`) does not have word for word: new on Windows, or worded differently. `%1`, `%2`
stand for a name or a number the app fills in, `{}` in the last column likewise. The last column holds the
Mac app's closest Hungarian, where one is close: the wording that changed. Not shipped in the zip.
Generated 2026-12-02 from main d3e39b7 (W0 to W5); strings added after that are not in it.

Also by hand: the Magyarul part of `windows/README.txt` and the Windows part of `docs/operator-checklist.md`.

## Windows labels (check on the laptop)

Written without a Hungarian Windows at hand; the docs give each with the English one in brackets.

| Hungarian | English | Where |
|---|---|---|
| Összes kibontása | Extract All | the zip's right-click menu |
| A Windows megvédte a számítógépet | Windows protected your PC | SmartScreen, first start |
| További információ | More info | SmartScreen |
| Futtatás mindenképp | Run anyway | SmartScreen |
| Kiterjesztés | Extend | Win+P |
| Másodpéldány | Duplicate | Win+P |
| Gépház | Settings | Start menu |
| Speciális beállítások | Advanced options | Settings > Windows Update |
| Választható frissítések | Optional updates | Settings > Windows Update > Advanced options |
| Frissítések szüneteltetése | Pause updates | Settings > Windows Update |
| Személyre szabás | Personalization | Settings |
| Háttér | Background | Settings > Personalization |
| Egyszínű | Solid color | Settings > Personalization > Background |
| Rendszer | System | Settings |
| Kijelző | Display | Settings > System |
| Speciális kijelző | Advanced display | Settings > System > Display |
| Frissítési gyakoriság | Refresh rate | Settings > System > Display > Advanced display |
| Értesítések | Notifications | Settings > System |
| Ne zavarjanak | Do not disturb | Settings > System > Notifications |
| Kijelentkezés | Sign out | Start menu > account picture |
| Mégse | Cancel | the screen of an app that blocks sign-out |
| Alkalmazások | Apps | Settings (`README.txt`: uninstalling) |

## Top bar

| Hungarian | English | Closest on the Mac |
|---|---|---|
| Koncert (.concert.json), film (.movie.json), vagy egy klip a klipeket tartalmazó mappából | A concert (.concert.json), a movie (.movie.json), or any clip in a folder of clips | Koncert (.concert.json), film (.movie.json) vagy klipeket tartalmazó mappa |

## Banners and notices

| Hungarian | English | Closest on the Mac |
|---|---|---|
| Nyomd meg újra a Ctrl+Q-t a kilépéshez (3 mp) | Press Ctrl+Q again to quit (3 s) | Nyomd meg újra a Cmd+Q-t a kilépéshez (3 mp) |
| A(z) %1 fut: előbb lépj ki belőle (Ctrl+Q kétszer) | %1 is running a show: quit it first (Ctrl+Q twice) |  |

## Editor

| Hungarian | English | Closest on the Mac |
|---|---|---|
| Videók | Videos |  |
| Képek és videók | Images and videos |  |
| Film (.movie.json), vagy egy klip a klipeket tartalmazó mappából | A movie (.movie.json), or any clip in a folder of clips | Film (.movie.json) vagy klipeket tartalmazó mappa |

## Status line

| Hungarian | English | Closest on the Mac |
|---|---|---|
| a(z) %1 és a(z) %2 Windowson ugyanaz a billentyű | %1 and %2 are the same key on Windows |  |
| A slots.json nem olvasható (más program használja, vagy nincs jogosultság), a kép nincs mentve | slots.json cannot be read (in use, or no permission), the picture was not saved |  |
| A hibás slots.json félretéve: %1 | The broken slots.json was set aside as %1 |  |
| A grafika nem indult: %1. A kimenet nem működik. | Graphics failed: %1. The output stays off. |  |

## Preflight, recovery, logs and the output view

| Hungarian | English | Closest on the Mac |
|---|---|---|
| Naplók másolása az Asztalra | Copy logs to Desktop |  |
| Másolás… | Copying… | Másolás |
| Ne zavarjanak bekapcsolva | Do not disturb on | Ne zavarjanak (Fókusz) bekapcsolva |
| Windows Update szüneteltetve | Windows Update paused |  |
| Fekete háttér minden kijelzőn | Black background on every display | Fekete háttérkép minden kijelzőn |
| Jobb frissítési gyakoriság is van: Gépház > Rendszer > Kijelző > Speciális kijelző | A better refresh rate is available: Settings > System > Display > Advanced display | Jobb frissítési gyakoriság is van: Rendszerbeállítások > Kijelzők |
| A kijelzők nincsenek külön Spaces-ben | Displays do not have separate Spaces | A kijelzők nincsenek külön Spaces-ben: Rendszerbeállítások > Asztal és Dock |
| Nem ellenőrizhető: 10 mp alatt nem nyílt meg, a következő ellenőrzéskor újra próbálja | Not checked: it did not open within 10 s, tried again at the next check |  |
| Itt lejátszható, a Mac appban nem | Plays here, not on the Mac app |  |
| Naplók az Asztalon: %1 | Logs copied to the Desktop: %1 |  |
| A naplók nem másolhatók az Asztalra | Cannot copy the logs to the Desktop |  |
| A napló nem írható: %1 | The log cannot be written: %1 |  |

## The key list, the Advanced view, updates and the Claude command (W6)

| Hungarian | English | Closest on the Mac |
|---|---|---|
| Naprakész | Up to date | Naprakész{} |
| Claude Code: PowerShell-parancs, illeszd be a PowerShellbe | Claude Code: a PowerShell command, paste it into PowerShell |  |
| Előbb csomagold ki a zipet egy saját mappába, és onnan indítsd | Extract the zip to a folder of its own first, and start the app from there |  |

## Drill (only in Subito.exe --drill, hardware run 1)

| Hungarian | English | Closest on the Mac |
|---|---|---|
| SUBITO WINDOWS-TESZT | SUBITO WINDOWS TEST |  |
| Enter GO   Fel/Le NEXT   Szóköz lejátszás/szünet   Bal/Jobb 5 mp ugrás (Shift: 30 mp)   Alt+Bal/Jobb NEXT parkolása   Home elejére   B fekete   L 1. logó   Shift+L 2. logó   Ctrl+Q kétszer: kilépés | Enter GO   Up/Down NEXT   Space play/pause   Left/Right seek 5 s (Shift: 30 s)   Alt+Left/Right park NEXT   Home restart   B black   L logo 1   Shift+L logo 2   Ctrl+Q twice: quit |  |
| Tévé: | TV: |  |
| Gombok: | Keys: |  |
| Takarás: | Cover: |  |
| Utolsó gomb: | Last key: | Utolsó gomb |
| Utolsó GO: | Last GO: |  |
| Állapot: | Status: |  |
| Grafika: | Graphics: |  |
| Napló: | Log: |  |
| NINCS, a kimenet rejtve (Win+P: Kiterjesztés) | MISSING, the output is hidden (Win+P: Extend) |  |
| rajta van: %1 | covered by %1 |  |
| az appba mennek | reaching the app |  |
| NEM AZ APPBA MENNEK: kattints ebbe az ablakba | NOT REACHING THE APP: click this window |  |
| nincs | none |  |
| FEKETE | BLACK |  |
| %1. LOGÓ | LOGO %1 |  |
| GO elutasítva: nincs NEXT | GO refused: nothing is NEXT |  |
| GO elutasítva: a NEXT még nem kész | GO refused: NEXT has no frame ready yet |  |
| GO elutasítva: a NEXT nem játszható, lásd a naplót | GO refused: NEXT cannot play, see the log |  |
| Megy: %1 | Playing %1 |  |
| Kilépés: nyomd meg újra 3 mp-en belül | Press again within 3 s to quit |  |
| A(z) %1. logó üres, vagy nem tölthető be | Logo %1 is empty or cannot load |  |
| A mozgó logó nem játszható: %1 | The moving logo cannot play: %1 |  |
| A parkolás nem igazolt (%1), a GO engedélyezve | Park not confirmed (%1), GO allowed |  |
| Nincs klip: %1 | No clips in %1 |  |
| Klipek innen: %1 | Clips from %1 |  |
| megy | playing |  |
| szünetel | paused | Szünet |
| véget ért, az utolsó kocka áll | ended, last frame held |  |
| töltődik, a GO vár | loading, GO waits |  |
| NEM JÁTSZHATÓ, lásd a naplót | CANNOT PLAY, see the log |  |
| a napló nem írható az exe mellé | cannot write the log next to the exe |  |
| %1/%2. TESZT: %3 | TEST %1 OF %2: %3 |  |
| Y = igen   N = nem | Y = yes   N = no |  |
| Ctrl+Y = igen   Ctrl+N = nem (itt az Y és az N is tesztelendő gomb) | Ctrl+Y = yes   Ctrl+N = no (here Y and N are keys to test) |  |
| A teszt kész. Utolsó ellenőrzés, a kényszerített leállítás: egy második cmd ablakban itt írd be: taskkill /F /IM Subito.exe, próbáld az egeret a tévére húzni, aztán indítsd el újra: Subito.exe --drill, és lépj ki kétszer Ctrl+Q-val. Hozd el a mappából a Subito.log fájlt. | Test done. Last check, the forced stop: in a second cmd window here type taskkill /F /IM Subito.exe, try to move the mouse onto the TV, then start Subito.exe --drill once more and quit it with Ctrl+Q twice. Bring back the Subito.log file from this folder. |  |
| Eddigi GO-k: %1 / 30 | GOs so far: %1 of 30 |  |
| Hátralévő idő: %1 | Time left: %1 |  |
| Lenyomott gombok: %1 | Keys pressed: %1 |  |
| Tévé neve: | TV name: |  |
| Frissítés: | Refresh rates: | Frissítések |
| Tápellátás: | Power: |  |
| Hangeszköz: | Sound device: |  |
| Kimeneti ablak: | Output window: |  |

## Installer (`installer/subito.nsi`)

Its own lines only; the pages' Hungarian (Telepítés, Befejezés, the folder page) is NSIS's translation, which says
"Ön".

| Hungarian | English | Closest on the Mac |
|---|---|---|
| A(z) Subito fut: előbb lépj ki belőle (Ctrl+Q kétszer), aztán próbáld újra. | Subito is running: quit it first (Ctrl+Q twice), then try again. |  |
| Parancsikon az Asztalon | Desktop shortcut |  |
| A(z) Subito.exe még használatban van, talán a Claude miatt: előbb zárd be a Claude-ot és a programot, aztán próbáld újra. | Subito.exe is still in use, possibly by Claude: quit Subito and Claude first, then try again. |  |
| A(z) %1 mappában már más fájlok vannak. Válassz egy üres mappát, vagy egy korábbi Subito-telepítés mappáját. | %1 already holds other files. Pick an empty folder, or the folder of an earlier Subito install. |  |
| A(z) Subito %1 fájlja nem törölhető, ezért az Alkalmazások között marad: lépj ki belőle, aztán távolítsd el újra. | %1 files of Subito could not be removed, so Apps & features keeps listing it: quit Subito, then uninstall again. |  |
| A(z) %1 mappa megmarad: olyan fájlok vannak benne, amelyeket nem a telepítő tett oda. | %1 stays: it holds files the installer did not put there. |  |
| A beállítások, a billentyűkiosztás, a slotok és a naplók megmaradnak: %APPDATA%\Subito és %LOCALAPPDATA%\Subito\Logs. | Settings, key map, slots and logs stay: %APPDATA%\Subito and %LOCALAPPDATA%\Subito\Logs. |  |
