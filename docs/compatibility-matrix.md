# Feature compatibility matrix

Original behaviour against the native build. Original evidence: [reference-baseline.md](reference-baseline.md).
Tests of builds and packages: [TEST_RESULTS.md](../TEST_RESULTS.md). Systems and GPUs:
[COMPATIBILITY.md](../COMPATIBILITY.md).

| Status | Meaning |
|---|---|
| verified | checked against the original, with the evidence named |
| shown | the native screen exists and was compared, but with known differences or another random sequence |
| not verified | nothing in this document proves it, whether or not code exists |

Method P: same click path in both, `scripts/reference/compare.py`, tolerance 8. The native pictures are those in
`.local/captures/native` of 2026-12-23, 15:54–16:36. Their commit was not recorded, so the last column says "–". They
have to be repeated on a release commit.

## Saves

### Written natively, loaded in the original

`.local/saves-native/save_000`–`004.piz` (written 16:38), each alone in slot 0 of a fresh game folder, opened with
"Continue game" in the original under Wine 11.23. Repeat with `scripts/reference/run.sh play native-save-<stage> --seed 42`.
Pictures: `.local/captures/reference/native-save-*`.

| File | Title in the list | Time in the file | Clock after loading | Also seen in the original | Result |
|---|---|---|---|---|---|
| `save_000.piz` | fresh | 00:05, quarter 1 | the same | 1,000,000 $, no building | PASS |
| `save_001.piz` | leased | 00:15, quarter 1 | the same | 995,726 $, restaurant "Peso" opens, no staff, rent 3274 $ | PASS |
| `save_002.piz` | staffed | 00:40, quarter 1 | the same | 995,706 $, six shifts in the plan, the added blue chair | PASS |
| `save_003.piz` | recipe | 00:55, quarter 1 | the same | own recipe "Pizza No-name", 0.77 $, in the list | PASS |
| `save_004.piz` | third quarter | 10:10, quarter 3 | the same | 982,496 $, staff, chair, balance page with 5384 $ costs | PASS |

The clock was read from guest memory right after loading and again six seconds later; it ran on in all five. Playing
on for a longer time, and saving such a game again in the original, was not tried.

### Other save features

| Feature | Original | Native status | Validation | Deviations | Remaining | Source | Commit |
|---|---|---|---|---|---|---|---|
| Load original saves | `save\games\*.piz` | six files load (reported by the lead) | lead's native run | none reported | the other three reference saves | `src/game/saves.cpp` | – |
| Save, load, name dialog | `system` path | verified | P: load list, question, loaded, save list, name 0.000 %; after saving 0.6 % | after saving, the "End game" button under the resting pointer is drawn in another state | why | `src/game/saves.cpp` | – |
| Automatic saves | `auto_000`, `auto_001`, every 1 minute or more | not verified | – | – | run `autosave` | `src/game/saves.cpp` | – |
| Campaign save | `campaign-london.piz` | not verified | – | – | both directions | `src/game/saves.cpp` | – |

## Screens and play

| Feature | Original | Native status | Validation | Deviations | Remaining | Source | Commit |
|---|---|---|---|---|---|---|---|
| Main menu, options, load list | static pages | verified | P: 0.000 % | none | – | `src/win32`, `src/renderer` | – |
| Campaign start page | London | verified | P: 0.000 % | none | playing a mission | same | – |
| Character, free game set-up | names and faces are random | shown | P: 0.3–1.7 % | names, faces, scores differ | repeat with equal seed | same | – |
| Settings, end question | `system` path | verified | P: 0.000 % | none | whether changed settings are kept | same | – |
| Results | after "End game" | shown | P: 0.2–0.9 % | company names and logos differ | equal seed | same | – |
| Films | Escape skips, 30 pictures/s | not verified | credits differ, but at other film positions | – | compare equal frames and sound | `src/win32`, `src/audio` | – |
| City view, both zooms, map | 12 pictures/s idle | shown | P: 1.5–5.2 % | traffic and people move in both | a check that does not depend on time | same | – |
| Right-button scrolling | 16–21 pictures/s | shown | P: 54 %; two original runs differ by 53 % | distance depends on time | compare distance over time | `src/game/scroll.cpp`, `timing.cpp` | – |
| Leasing a building | question, 3274 $ | verified | `save_001` in the original | none | buying, selling, building | same | – |
| Restaurant inside | furniture, staff | shown | P: 3.9–5.5 %; `save_002` in the original | furniture layout and names are random | equal seed; customers | same | – |
| Hiring, furniture | staff plan, chair 20 $ | verified | `save_002` in the original | none | dismissing, selling | same | – |
| Recipe editor | ingredients, new recipe | verified for a new recipe | P: 0.02 %, clock digits only; `save_003` | supplied recipes differ by 27–31 % because they are random | cutting tools, menu cards | same | – |
| Statistics | six pages | shown | P: 0.1–1.2 % | names, random values | pages with real sales | same | – |
| World clock | 1.6 game minutes/s | not verified | – | – | measure 75 s natively | `src/game/timing.cpp` | – |
| Sound and music | DirectSound, see baseline | not verified | – | – | record both | `src/audio`, `src/win32/dsound.cpp` | – |
| Window focus loss | not measured | not verified | – | – | measure the original first | `src/win32/user32.cpp` | – |
| Rivals, missions, crime, loans, bankruptcy, victory | not captured | not verified | – | – | needs long play | guest code | – |

## Faults of the original

| Fault | Evidence | Native status |
|---|---|---|
| F5 with furniture on the pointer: read through NULL at 0x4ED5AC | three runs under Wine | not verified; the same guest code runs, so it should be expected |
