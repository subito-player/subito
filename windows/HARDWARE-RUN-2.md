# Hardware run 2: the whole Windows app

One sitting on the Windows laptop with the TV or the projector, about 2 hours. You walk the Windows section of
`docs/rehearsal-test.md` and write down what you see at each step. Background: `docs/windows-plan.md`, checkpoint
W6. If hardware run 1 (`HARDWARE-RUN-1.md`) has not been done yet, do it first, with the same app zip. Windows labels
are given in Hungarian with the English one in brackets.

## On the Mac

1. In the Subito folder run `make samples win-zip win-tests-zip`.
2. Copy to a USB stick:
   - `build/Subito-<version>-windows-x64.zip`: the app.
   - `build/Subito-<version>-windows-x64-tests.zip`: the core's tests for step 9.
   - The folder `build/samples`.
   - A real show folder with accented letters (á, é, ő, ű) in its folder, movie and clip names, for step 3.
3. Print the Windows part of `docs/operator-checklist.md` and the Windows section of `docs/rehearsal-test.md`.

## On the laptop

1. Copy everything from the stick to the Desktop.
2. Right-click the app zip, Összes kibontása (Extract All), to the Desktop: a folder `Subito`. Do the same with the
   tests zip: a folder `Subito-tests`. Keep both folders side by side on the Desktop: the tests use the app in
   `Subito`. Never start anything from inside a zip.
3. Move the `samples` folder into the `Subito` folder, so that `Subito\samples\samples.concert.json` exists.
4. Connect the TV over HDMI, press Win+P and pick Kiterjesztés (Extend), not Másodpéldány (Duplicate). Go through
   the Windows part of the operator checklist.
5. Open the `Subito` folder, click into the address bar, type `cmd` and press Enter. In the black window type
   `Subito.exe samples\samples.concert.json` and press Enter.
6. If Windows says "A Windows megvédte a számítógépet" (Windows protected your PC): További információ (More info),
   then Futtatás mindenképp (Run anyway). If it blocks the app with no such button, write down the exact message and
   stop there.
7. Walk the Windows section of `docs/rehearsal-test.md`, steps 2 to 11, in order. Write Y or N next to each check
   and anything odd, with the time. In step 8 type 200 into the stress test's switch count: it starts at 1000. Step
   11 (sign-out) comes last because Windows may end the session there.

## Bring back

1. The logs from steps 10 and 11: Ctrl+Alt+D for the Advanced view, then "Naplók másolása az Asztalra" (Copy logs to
   Desktop) puts `Subito-logs-<date>-<time>.zip` on the Desktop (a folder `Subito logs <date> <time>` if zipping fails).
2. From the `Subito-tests` folder: `tst_vectors-report.txt`, `tst_paths-report.txt` and `tst_core-report.txt`.
3. The show file you changed in step 3 (its `.movie.json` or `.concert.json`).
4. Your notes, and phone videos if you shot any.

## If something goes wrong

- "vulkan-1.dll was not found": update the graphics driver (Gépház > Windows Update > Speciális beállítások >
  Választható frissítések (Settings > Windows Update > Advanced options > Optional updates)), then try again.
- The app shows nothing at all: start it from the cmd window as in step 5 and copy what the black window prints.
- `run-tests.cmd` ends with "... of 3 failed": bring the reports as they are and go on.
- The antivirus removes `Subito.exe` or a test program: write down its exact message and stop there.
