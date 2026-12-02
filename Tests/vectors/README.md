# Shared behaviour vectors

Swift is the oracle. People write `input`; `make vectors` runs it through CueCore and writes `expected`.
`VectorTests` fails when a stored `expected` differs from what CueCore computes now, naming the file, the case and
the first differing field. The Windows port replays the same files against its C++ core.

## Format

```json
{ "format": 1, "cases": [{ "name": "...", "input": { ... }, "expected": { ... } }] }
```

- One file per CueCore module. Plain JSON, nothing a `QJsonDocument` cannot read.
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
