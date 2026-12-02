# Rehearsal test script

For the owner and the operator at the first rehearsals. The old two-laptop rig stays on the HDMI switch the whole
time. Note every surprise in the log at the bottom; it drives v0.2.

## Before the orchestra arrives (owner, ~20 min)

1. `make samples app`, copy the show folder to the Mac, run through `docs/operator-checklist.md`.
2. Start with the sample concert: `build/Subito.app/Contents/MacOS/Subito build/samples/samples.concert.json`.
3. On the real projector, with the frame counter of the sample clips visible:
   1. GO through every cue. Expect no black frame and no flash between clips (frame counter jumps straight to the
      next clip). `grep switch ~/Library/Logs/Subito/*.log` shows key-to-switch times.
   2. B, B during a clip: instant cuts. L, L: the logo fades in and out (0.5 s). Shift+L while logo 1 is up: instant
      swap. GO while a logo is up: instant cut, no logo dissolving over the new clip. Mash L: always ends fully logo or
      fully picture. The clip keeps running underneath throughout.
      Shift+L (sample logo 2 is a looping video): fades in from its first frame, the orbiting square never jumps at
      the loop point, GO onto the "Logo 2" cue is an instant cut with no black frame.
   3. Space, arrows, Home, Opt+Right on the next clip, then GO: starts from the parked point. Park and GO within a
      frame or two: the frame counter must start at the parked frame, never show the previous one.
   4. Let a clip end: last frame holds. GO to the break: countdown, title holds at 0:00. Title and countdown sit
      centred on the projector, as in the LIVE preview.
   5. Move the cursor towards the projector: it stops at the laptop edge.
   6. Unplug HDMI during a clip: nothing on the laptop panel, red NO PROJECTOR. Replug: picture returns in the same
      state. Write down the projector's refresh rates from the top bar.
   7. `grep "NOT ready" ~/Library/Logs/Subito/*.log` is empty.
   8. Slots (USB numpad): Szerkesztés, click Slot 1, Választás... an image (tag KONCERT); click Slot 2, Minden koncert
      (alap), a looping video (tag ALAP). Leave edit mode. Numpad 1 and a click on Slot 1 fade it in and out while the
      clip keeps running underneath; numpad 2 while slot 1 is up cuts straight across. Numpad 5 (empty): nothing
      changes on the projector, the status line says why. `?` opens the key list and the keys still drive the show.
      Concert mode, locked: click Slot 1 fades it in; no Edit button.
   9. Logo names: Szerkesztés, click Logó 1, Név "Blades of Chaos": the button, a logo item in the list and the TAKARVA
      tag read it, the projector shows no name. Clear the name: "Logó 1" again.
   10. LIVE preview: while a clip runs, press B, L, Shift+L (the loop) and numpad 1, each on and off. LIVE matches the
       projector every time, the logo fade and the moving loop included; the TAKARVA tag says "fut" (running) and the
       timers keep counting.
   11. Back across clips: rehearsal mode, GO a clip whose previous clip (same movie) has a planned end well over 5 s,
       press Left within its first 5 s. The previous clip continues just before its planned end, no black frame and no
       frame 0 in between; NEXT shows the clip it came from. Otherwise Left stops at 0:00: concert mode, the same press;
       the first clip of a movie.
4. Load the real show (Open in the top bar, then the clip folder or the concert file). Preflight line is green;
   click it for the list, tick the manual checks.
5. Editor (rehearsal mode): Szerkesztés, check the clip order, set planned end and tail on one clip (markers move),
   add a 20-minute break with countdown between the two halves, add Logo 1 at the end. Relaunch: same show.
6. Advanced view (Ctrl+Opt+D): GO times fill in (expect well under 100 ms), memory against launch. Cheat sheet button:
   print it for the operator. Then a 200-switch stress run watching the projector; any key stops it.
7. Output view (rehearsal only, status row "Nézet"): Ablakban gives a floating, resizable output window; Kikapcsolva
   hides the output while previews and GO keep working; back to Teljes képernyő lands on the projector again.
8. Concert mode: click Koncert twice. The output view returns to fullscreen by itself. Red banner, Dock and menu bar gone, Cmd+Tab blocked, M refused. Unlock with two
   clicks (orange), Lock again.
9. Logout refused: back in rehearsal, Cmd+Q once, then Apple menu > Log Out within 3 s: the app stays and macOS says
   it cancelled the logout. Dock > Quit asks like Cmd+Q. `grep "logout, restart or shutdown refused"` in the log.

## During rehearsal (operator drives, owner beside)

1. Operator runs the real cues with Enter only; owner watches the projector, not the laptop.
2. Conductor restarts mid-piece: operator arms the nearest clip, parks it (Opt+arrows or the slider under NEXT),
   presses GO when the orchestra reaches that point.
3. Cover drill: B during a clip, then B again: picture returns in sync with the music.
4. Pause drill: B, Space, wait, B, Space: continues from the same frame.
5. Sound drill (rehearsal only): M, M within 3 s turns the soundtrack on; M mutes at once.
6. Recovery drill in a break: `kill -9` the app (owner, terminal), flip the switch to the backup rig, relaunch.
   Expect black on the projector and "Recovered. Was playing ..." on the laptop. Flip back.

## Acceptance (before the first concert)

- Cold start to black output under 5 s.
- 2-hour soak: a long show running, no glitch, memory flat (Advanced view).
- 1000 random GO/black/logo switches from the stress runner with no visible artefact.
- `kill -9` then relaunch returns to black.

## Windows (hardware run 2)

On the Windows laptop with the TV or the projector, one sitting, about 2 hours; the day's sheet (what to copy, what to
bring back) is `windows/HARDWARE-RUN-2.md`. Keys as on the Mac with Ctrl for Cmd and Alt for Opt. Windows labels are
given in Hungarian with the English one in brackets. Log: `%LOCALAPPDATA%\Subito\Logs\YYYY-MM-DD.log`, searched in cmd
with `findstr "switch" "%LOCALAPPDATA%\Subito\Logs\*.log"` instead of grep. Note every surprise in the Log below,
"Windows" in the first column.

1. Setup: both zips extracted side by side on the Desktop (`Subito`, `Subito-tests`), `samples` copied into
   `Subito`, the Windows part of `docs/operator-checklist.md` done (Win+P Kiterjesztés (Extend), Ne zavarjanak (Do
   not disturb), Windows Update paused, black background).
2. Sample concert: in cmd in the `Subito` folder, `Subito.exe samples\samples.concert.json`. Walk steps 3.1 to 3.6
   and 3.8 to 3.11 of "Before the orchestra arrives" (Alt+Right for Opt+Right; the key list is the `?` button in the
   top bar, not a key, closed by the same button or Bezárás (Close)). The preflight line is green; click it, tick the
   Windows list (Do not disturb, Windows Update paused, black background, backup rig).
   Window size, in rehearsal and again in concert: minimize Subito and click it in the taskbar, then Win+D (Asztal
   megjelenítése (Show desktop)) and Win+D again. Each time the window fits the screen: Hang (Sound) at the right
   whole, the status line above the taskbar. Then Beállítások > Rendszer > Kijelző > Méretezés (Settings > System >
   Display > Scale) at 150%, and back after: at 150% nothing is cut and Lejátszás (Play) reads whole, maybe smaller.
   `findstr "control window:"` in the log shows each change with the window's and the screen's size.
3. Real show from the Mac: copy a show folder with accented names (á, é, ő, ű in folder, movie and clip names) from
   the Mac over a USB stick and open it (Megnyitás (Open)). Every cue loads, no red dot, preflight green. Change one
   planned end, quit, start again: same show with the change. Copy the changed file back to the Mac: the Mac app
   opens it.
4. Forced stop: while a clip plays, type `taskkill /F /IM Subito.exe` in a second cmd window. Note what the TV
   shows. Start Subito again by double-clicking `Subito.exe` in the `Subito` folder: black on the TV,
   "Helyreállítva. ..." (Recovered) on the laptop.
5. Second launch: while Subito runs, double-click `Subito.exe` again: the running app comes to the front, no second
   window opens, the TV does not change.
6. Concert mode: click Koncert (Concert) twice. The output view returns to fullscreen by itself, red banner, M
   refused, no Edit button. Alt+Tab to another window: the TV stays clean and the red keys banner shows; a click on it
   brings the keys back (Alt+Tab and the Windows key are not blocked on Windows). Unlock with two clicks (orange),
   Lock again. Quit: Ctrl+Q twice, then a click on the banner.
7. Hungarian: every screen in Hungarian (top bar, list, editor, picture inspector, preflight panel, Advanced view,
   banners and notices); note odd wording. The Windows-only strings are listed in `windows/HU-PROOFREAD.md`.
8. Stress, in rehearsal mode: Advanced view (Ctrl+Alt+D), Stresszteszt (Stress test): type 200 into the switch count
   (it starts at 1000), Indítás (Start), and watch the TV; any key stops it. GO times well under 100 ms, memory
   against launch noted.
9. Core tests on NTFS: double-click `run-tests.cmd` in the `Subito-tests` folder. `tst_vectors`, `tst_paths` and
   `tst_core` each print `Totals: ... 0 failed, 0 skipped`, then "All 3 passed."; their reports (`tst_*-report.txt`)
   stay in the folder. They run the path and NFC rules on a real NTFS disk, which neither Wine nor the Mac has.
10. Logs: Advanced view (Ctrl+Alt+D), "Naplók másolása az Asztalra" (Copy logs to Desktop): one
    `Subito-logs-<date>-<time>.zip` lands on the Desktop (a `Subito logs <date> <time>` folder instead when zipping
    fails). Bring it back with the three test reports.
11. Logout refused, last because it may end the session. Rehearsal mode, a clip playing.
    1. Find the way first: open the Start menu, click your account picture, see Kijelentkezés (Sign out), press Esc.
    2. Without touching Subito's keys: Start, your picture, Kijelentkezés (Sign out). Windows names Subito as the app
       that blocks it ("... quit it first (Ctrl+Q twice)"); press Mégse (Cancel). Subito still plays.
    3. Click into Subito, press Ctrl+Q once, and within 3 s: Start, your picture, Kijelentkezés (Sign out). The same
       screen, Mégse (Cancel), Subito still plays: the sign-out never counts as the second press.
    4. `findstr "logout or shutdown refused"` in the log shows both. If Windows signs out anyway in 2 or 3, that is the
       finding: write down which, sign in again and start Subito. Either way, copy the logs as in step 10 once more.

## Companion notes (draft, not final)

**Not final.** The phone/tablet companion is not designed yet and nothing below is decided. These notes are the input
for its design after the rehearsal.

Guess to check against (2026-11-10):

- Owner in the orchestra (trumpet): phone on the stand, glance only. LIVE clip and time to planned end, NEXT, one
  "all OK" line or the problem. Nothing to press.
- Conductor: sees what the audience sees and where the clip is (time, later bar number); can send a request to the
  operator's screen ("restart from bar 57", "black"). Never drives the projector; the operator presses every key.
- A web page served by the Mac on local Wi-Fi, opened by QR code, no app to install.

Write down every moment you (from your chair) or the conductor wished to see or do something without walking to the
laptop, and what happened instead.

| Time | Who | Wanted to see or do | What happened instead |
|---|---|---|---|
| | | | |

## Log

| Time | What happened | What the operator expected | Fix idea |
|---|---|---|---|
| | | | |
