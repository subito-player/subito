# Hardware run 1: the Windows output

One sitting on the Windows laptop with the TV, about 45 minutes. The app shows each step at the top of its window
and asks a yes or no question; it writes your answer and its own measurements into a log. You only bring back the
log. Background: `docs/windows-plan.md`, checkpoint W1.

## On the Mac

1. In the Subito folder run `make samples win-zip`.
2. Copy two things to a USB stick: `build/Subito-<version>-windows-x64.zip` and the folder `build/samples`.

## On the laptop

1. Right-click the zip, Extract All, to the Desktop. You get a folder `Subito`. Never start it from inside the zip.
2. Copy the `samples` folder from the stick into that `Subito` folder (so `Subito\samples\samples.concert.json`
   exists).
3. Connect the TV over HDMI. Press Win+P and pick Extend (not Duplicate). The laptop screen stays the main display.
4. Open the `Subito` folder, click into the address bar, type `cmd` and press Enter. In the black window type
   `Subito.exe --drill` and press Enter.
5. If Windows says "Windows protected your PC": More info, Run anyway. If it blocks the app with no such button,
   write down the exact message and stop there.
6. The control window fills the laptop screen, the TV goes black. Answer each question with Y (yes) or N (no) on the
   laptop keyboard. If keys do nothing, click into the control window first (the "Keys" line turns red when they do
   not reach the app).

Quit at any time with Ctrl+Q twice. Hungarian is the default; a file `options.txt` in the folder with the line
`lang=en` switches the app to English.

## Steps

### 1. Picture fills the TV

Press Enter: the first clip plays on the TV. Y if the picture covers the whole TV with no desktop, taskbar or gap at
any edge. Only if not: answer N, quit with Ctrl+Q twice, put the line `scaling=0` into `options.txt` in the folder
(create it with Notepad), start `Subito.exe --drill` again and redo step 1. That costs one step, not the run.

### 2. 30 GOs

Press Enter 30 times, about one second apart; the app counts. Y if every change went straight to the next picture,
with no black flash, no old frame and no stutter. If you can, film the TV in slow motion with a phone meanwhile.

### 3. Alt+Tab

While a clip plays: Alt+Tab to another window, then click back into the control window. Y if the TV picture stayed
clean (no flash, nothing on top of it).

### 4. Windows key

While a clip plays: the Windows key, then Esc, then click back into the control window. Y if the TV stayed clean.

### 5. Notification

While a clip plays: plug or unplug the charger so that Windows shows a notification. Y if the TV stayed clean.

### 6. Volume keys

While a clip plays: volume up and down. Y if the TV stayed clean.

### 7. Again, with a border

Only shows up if you answered N in step 3, 4, 5 or 6. The TV picture now has a thin border: repeat steps 3 to 6.
Y if the TV stayed clean this time.

### 8. Black and logos

While a clip plays: B (black at once), B again (clip back), L (logo fades in over half a second), L again (fades
out), Shift+L (the moving logo fades in from its start), Shift+L again (fades out). Y if it all looked like that.

### 9. Unplug and plug back

While a clip plays, pull the TV's HDMI cable, wait 5 seconds, plug it back in. Y if the picture never showed up on
the laptop screen and came back on the TV, still playing.

### 10. Mouse

Move the mouse towards the TV. Y if the pointer stops at the edge of the laptop screen.

### 11. 15 minutes idle

Press Enter so a clip runs, then do not touch the laptop for 15 minutes (the app counts down). Y if the laptop
screen and the TV stayed on, with no sleep and no screen saver.

### 12. Every key

Press every key of the keyboard once (not the Windows key), then, if the keyboard has one, every numpad key with
NumLock on, and again with NumLock off. Each press shows in the window. Answer with Ctrl+Y or Ctrl+N here, because
Y and N are keys under test. Y if every key showed up.

### 13. Numbers

The window lists the TV's name, its refresh rates, power and the sound device. Y if they look right (the TV's real
name, the charger state you see).

## Forced stop (after step 13)

The app says "Test done". Then:

1. Open a second cmd window in the `Subito` folder (address bar, `cmd`, Enter) and type `taskkill /F /IM Subito.exe`.
   The app vanishes at once, as in a crash.
2. Try to move the mouse onto the TV and note whether it gets there.
3. Start `Subito.exe --drill` once more and quit it straight away with Ctrl+Q twice. Its first lines in the log say
   whether Windows still kept the pointer on the laptop.

## Bring back

From the `Subito` folder: `Subito.log`, `Subito-mpv-A.log`, `Subito-mpv-B.log` (and `options.txt` if you made one),
plus the slow-motion video if you shot one.

Only if the picture flashed or stuttered (N in step 2 or 7): run the old spike build (`SubitoSpike.exe`, a separate
zip with its own README) on the same TV for comparison and bring back its logs too.

## If something goes wrong

- "vulkan-1.dll was not found": update the graphics driver (Windows Update, optional updates), then try again.
- The status says the graphics failed (red): bring the log as it is.
- `options.txt` takes one setting per line: `scaling=0` (step 1 only), `border=1` (thin border), `inset=1` (one
  pixel short at the bottom), `lang=en`. Anything the app does not know is named as a warning in `Subito.log`.
