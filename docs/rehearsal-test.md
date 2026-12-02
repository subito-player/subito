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
