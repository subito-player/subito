# Shared behaviour vectors

Swift is the oracle. People write `input`; `make vectors` runs it through CueCore and writes `expected`.
`VectorTests` fails when a stored `expected` differs from what CueCore computes now, naming the file, the case and
the first differing field. The Windows port replays the same files against its C++ core.

## Format

```json
{ "format": 1, "cases": [{ "name": "...", "input": { ... }, "expected": { ... } }] }
```

- One file per CueCore module, the small ones together in `misc.json`. Plain JSON, nothing a `QJsonDocument` cannot
  read.
- Written by `make vectors`: keys sorted (`format`, `name`, `input`, `expected`, `type` first), 2-space indent, an
  array or object that fits in 120 columns on one line, one trailing newline. Combining marks are `\u` escapes, so an
  NFD name stays visible. Run `make vectors` after writing a new case; the file must not change on a second run.
- Numbers are written in the shortest form that reads back the same (`0.3`), whole numbers without a fraction.
  Compare numbers as doubles, never as text.
- Times are seconds after a fixed t0. Paths are `$ROOT/...` with `/`; each side maps `$ROOT` to a folder of its own.
  Paths in `expected` are NFC, whatever form the input used.
- A plain value is a string (`"a"`, `"concert"`, `"go"`). A value with a payload is an object with one key, named
  as the Swift case: `{ "seekLive": -5 }`, `{ "logo": 2 }`. `null` where Swift has nil.

## showstate.json

- `input`: `cues` (optional, the list `ShowState` starts with), `mode` (optional, `restoreMode` before the first
  step), `steps`: `{ "at": seconds, "command": ..., "livePosition": optional }`.
- Cue: `{ "type": "clip", "file", "number"?, "plannedEnd"? }`, `{ "type": "black" }`, `{ "type": "logo", "logo" }`,
  `{ "type": "break", "minutes", "countdown"?, "text"? }`. Each also takes `movie`, the 0-based movie index (left out
  for a concert-level cue). A clip's number comes from its file name when left out.
- Command: the `Command` cases, payloads as in `{ "toggleCover": "black" }`, `{ "toggleCover": { "logo": 1 } }`,
  `{ "requestMode": "concert" }`, `{ "armedReady": { "slot", "file", "duration" } }`, `{ "liveEnded": "a" }`. Four
  more call the `ShowState` methods of that name: `{ "replaceCues": [cues] }`, `{ "applyEdit": { "cues",
  "indexMap" } }` (one entry per old cue: its new index, `null` when it was deleted), `"cancelPending"`, and
  `"activePending"`, which reads the banner at the step's `at` and changes nothing.
- `expected`: `steps`, the effects of each step, and `final`, the state after the last one. An `activePending` step
  gives `[{ "activePending": notice or null }]` instead of effects.
- Effects: `{ "load": { "slot", "file", "at" } }`, `{ "seekTo": { "slot", "to" } }`, `{ "seekBy": { "slot", "by" } }`,
  `{ "play": slot }`, `{ "pause": slot }`, `{ "show": base }`, `{ "setCover": cover or null }`,
  `{ "setMuted": bool }`, `{ "notice": notice }`, `"quit"`. Base: `"black"`, `{ "logo": n }`, `{ "clip": slot }`,
  `{ "break": { "minutes", "countdown", "text", "startedAt" } }`.
- A case whose `input` is `{ "fadesCover": [{ "from", "to", "withGo" }] }` pins `ShowState.fadesCover`; `expected`
  is one boolean per row.

## keymap.json

- `input`: `keymap`, the content of keymap.json (`null`: no file), and `presses`, chords to look up.
- `expected`: `keys` (canonical chord name to action) and `presses` (chord as written to action or `null`), or
  `error`, the message the app shows before it falls back to the default map. Actions are commands as above, plus
  `"advanced"`.
- A canonical chord name is the modifiers in the order Ctrl, Cmd, Opt, Shift, then the key, joined with `+`
  (`Ctrl+Opt+D`, `Opt+Shift+Left`). A single-character key is uppercased; named keys are those in
  `KeyChord.namedKeys`, spelled as there.
- Not pinned: the unreadable-file message, which is the operating system's.

## models.json

- `input`: `kind` (`movie` or `concert`) and `show`, the file content. Errors name the file `show.<kind>.json`.
- `expected`: `decoded` (clip number and title as the app shows them, logos and slots with `loops`) and `saved`, the
  file `ShowLoader` writes, as lines: each line followed by `\n`, byte for byte. Or `error`.

## Files on disk (document, loader, slots `file`, recovery, misc `textTail`, mcp)

- Each case (or row) gets a fresh folder as `$ROOT`, its real path with symlinks resolved, so the paths the core
  resolves map back to `$ROOT`. A path that does not start with `$ROOT/` stays as written (`/Volumes/USB/x.mp4`); no
  case may reach above `$ROOT`, whose parent differs per machine.
- `files`: relative path to content. An object or array is written as compact JSON (key order differs per runner, so
  a case that reads a file back byte for byte gives it as text), a string as UTF-8 text, a path ending in `/` is an
  empty folder.
- `tree`: every file and folder under `$ROOT` afterwards, relative, folders with a trailing `/`, NFC, in code point
  order. A file's content read back is `lines`, as `saved` in `models.json`.
- A `ShowError` is its description, except a missing file: `{ "missing": path }`, as its description names the full
  path in the platform's spelling. Names and titles a file system hands back are compared NFC.
- Not pinned: errors the operating system words (a folder that cannot be listed, a save into a missing folder).

## document.json

- `input`: `files`, `open` (through `ShowDocument.load`, or `loadReadOnly` with `readOnly: true`), `autosave` (save
  every changed file after an edit, as the app does), `steps`.
- A place is `"<path>#<index>"`. Steps, one object each: `{ "edit": edit, "live": n? }`, `{ "isLocked": place,
  "live": n? }`, `{ "insertionPlace": "item" | "clip" | "movie", "selected": place? }`, `{ "dropPlace": place,
  "onto": row index }`, `{ "save": path }`, `{ "sameAs": path, "readOnly": bool? }` (that file loaded now equals
  the document).
- Edits, named as the `Edit` cases: `{ "insert": { "item": item as in a show file, "at": place } }`, `{ "insertClips":
  { "files", "at" } }`, `{ "insertMovie": { "movie": movie file, "file", "at": n } }`, `{ "delete": place }`,
  `{ "move": { "from": place, "to": n } }`, `{ "renameConcert": text }`, `{ "renameMovie": { "file", "title" } }`,
  `{ "renameClip": { "at", "title" } }`, `{ "setBrief": { "at", "text" } }`, `{ "setBreakText": { "at", "text" } }`,
  `{ "setClipTimes": { "at", "plannedEnd", "tail" } }`, `{ "setBreak": { "at", "minutes", "countdown" } }`,
  `{ "setLogo": { "at", "logo" } }`, `{ "replaceClipFile": { "at", "file" } }`, `{ "setPicture": { "picture", "to" } }`
  with `to` `"default"`, `"empty"` or `{ "name", "file" }`.
- `expected`: `steps` (an edit gives `{ "refused": refusal }` or `{ "indexMap", "changed", "touched", "saved"? }`,
  `saved` being each changed file's lines; queries give their answer), `final` (`url`, `title`, `logos` as
  `{ "image" | "loop": path }` or `null`, `cues`, `rows`) and `tree`; or `error` when the show does not open.
- Cue: `{ "type": "clip", "file": resolved path, "title", "movie"? }`, `{ "type": "black", "movie"? }`,
  `{ "type": "break", "minutes", "countdown", "text" }`, `{ "type": "logo", "logo" }`. Row: `{ "cue": n, "place",
  "movie"? }` or `{ "header": movie index, "title", "place"?, "movie" }`.

## loader.json

- `input`: `files`, `steps`, each `{ name: path }`: `movieFromFolder`, `movieFile`, `importFolder`, `openMovie`,
  `createConcert`, `loadMovie`, `loadConcert` (gives the flattened `cues`), `read` (lines); plus `{ "write": files }`
  and `{ "relativePath": { "to", "from" } }`.
- `expected`: `steps` (`movie` decoded as in `models.json`, `url`, `cues`, or `error`) and `tree`.

## slots.json

- `merge`, `write`, `inspector`: `defaults` (the default set's file), `concert` (a concert file or `null`) and
  `concertFile` (`$ROOT` is `/vectors`, no disk). `merge` gives the eight pictures (`{ "name", "image" | "loop",
  "source" }` or `null`); `write` takes `rows` of `{ "picture", "change": { "name" } | { "file" } | "empty", "scope" }`,
  the picture shown being the merged one, and gives `{ "defaultSet", "concert" }` (`null` for no change) or `null`;
  `inspector` gives, per picture, `concertOverrides`, `canEmpty` per scope and `slotName`.
- `file`: the default set's file at `$ROOT/slots.json` (`content`, `null` for none) and `steps`: `"load"`,
  `{ "setPicture": { "picture", "to" } }`, `{ "save": { "overBroken", "now": seconds since 1970 } }`,
  `{ "write": content }`. A set-aside file's time is local, so its name reads `slots.broken-<time>.json`; the
  Windows `tst_core` pins the exact name under a fixed `TZ`.
- `refusesCover`: rows of `{ "command", "cover", "showable": [n] }`, one boolean each.

## recovery.json

- `plan`: rows of `{ "state", "argument" }`: the state.json content (`null`: no file), read through `Recovery.load`,
  and the launch argument (`null`: none); each gives `{ "plan", "recoveries" }`. Plan: `{ "open": path }`,
  `{ "recover": { "show", "mode", "arm", "at" } }`, `{ "skipRecovery": { "show", "mode" } }` or `"empty"`.
- `save`: a state.json content, loaded, saved to `$ROOT/app/state.json`: `loaded` (dates as seconds since 1970),
  `saved` lines and `same` (the saved file loads back equal). Not pinned: a launch argument naming the same show in
  another case or form, which Windows treats as the same show (`tst_paths`).

## clock.json, displayroles.json, misc.json

- `clock`: `{ "seconds": [text] }` gives a number or `null` each, `{ "text": [seconds] }` the field text.
- `displayroles`: `{ "roles": [{ "displays": [{ "id", "mirrorOf"?, "builtIn"?, "active"? }], "main", "preferred"? }] }`
  gives `{ "control", "candidates", "output", "mirror" }` each.
- `misc`: one family per case: `launchArguments` (argument lists), `outputPresentation` (`requested`, `mode`),
  `droppedFile` (`file`, `isFolder`, `isVideo`), `nearestPoint` (`point` `[x, y]`, `rects` `[[x, y, w, h]]`),
  `textTail` (`text` or `null`, `count`, `maxBytes`?), `timingStats` (value lists), `recentTimings` (`capacity`,
  `record`), `stressRun` (`total`, `mode`, `steps` of `{ "record": ms }`, `"count"`, `"stop"`; `null` when it does
  not start).

## preflight.json

- One family per case. `clip`: rows of `{ "clip": { "file", "plannedEnd"?, "tail"? }, "probe" }`, the findings of
  each. `cues`: `cues` as in `showstate.json`, `probes` by path, `logos` (`null`, `{ "image": path }` or
  `{ "loop": path }`); gives `findings` and `convertible`, the clips `Conversion.candidates` picks. `pictures`: each
  `null` or `{ "name"?, "image" | "loop": path }`, with `images` (decoded), `probes` and `failedLoops`; gives `findings`
  and `showable`. `system`: rows of system probes, the findings of each. `recommendedRate`: rate lists, a rate or
  `null` each.
- A probe holds `ClipProbe`'s fields (`exists`, `playable`, `width`, `height`, `fps`, `codec`, `duration`, `hasVideo`,
  `hasAudio`); fields left out keep its defaults, so `{}` is a missing file. A system probe likewise, `projector`
  being `true` unless given.
- A finding is `{ "severity", "kind", "detail", "cue"? }`, `cue` only on a cue's own finding.

## cheatsheet.json

- `input`: `keymap`, the keymap.json content read as `KeyMap(json:)` reads it (no GO needed; `null`: the default
  map), and `lang`. `expected`: `sections` (`title`, `rows` of `label` and `keys`) and the page as `html` lines.
- Keys read as Swift's `KeyChord.label` writes them (Cmd, Opt); the Windows names (Ctrl, Alt) are W3's.

## checkreport.json

- `arguments`: argument lists without the program name, each to `"app"`, `{ "check": path }`, `"mcp"` or `"usage"`.
  `usage`: a program name to the usage `text` (lines) and `exitCode`.
- `report`: `{ "show", "title", "cues", "findings" }` or `{ "show", "error" }` to `exitCode` and the report as `json`
  lines, NFC. Findings are given as `{ "severity", "kind", "cue"?, "detail"? }`.

## mcp.json

- The server is named `Player`, version `9.8.7`. Its check loads the show read only and reports its title and cues
  without findings, or the error report when it does not load (probing is the app's). Its trash moves a file into
  `$ROOT/Trash/`.
- `input`: `files`; `showFileFormat` (the text, `null` for none; `# Show files` when left out); `open`, the files open
  in the app (`null`: it cannot tell; none when left out), or `openShow`, an open show through
  `MCPServer.openFiles(showPath:)`; `steps`, request lines, a string as written or an object sent as compact JSON,
  `$ROOT` replaced in both; `read`, files to show afterwards.
- `expected`: `replies` (each reply line, `null` for none), `log`, `tree` and `read` (lines). Replies, log and lines
  show the folder as `$ROOT`, NFC.
- Not pinned: a missing show's message, which names its path in the platform's spelling.

## update.json

- `versions`: texts to the version or `null`. `compare`: pairs to `<`, `=` or `>`.
- `release`: `body`, the GitHub answer (an object as JSON, a string as text), and `running`, the version that asks;
  gives the outcome for `mac` and `windows`: `"upToDate"`, `{ "available": { "version", "url" } }` or
  `{ "failure": name }`.
