# High-resolution art

Builds the private art pack that `src/mirror` shows in place of the game's own pictures. All input and output lives under
`.local/art` (ignored). Nothing made here may be committed or published: it is derived from the game's art.

## What ships

`.local/art/pack` holds interface art, the main menu and the pages for wide windows, made with GPT Image 2 (through the
`codex` command line):

- scenes without interface for the pizza editor (`bg002`), the statistics (`bg003`) and the computer page of the ten cities
  (`op_back.<city>`), each from x -728 to 1324 of the original screen, at 4x and as a dithered picture at the original size;
- the start pages (character choice, free game, briefings, results) with a centred live panel and a clean column at the right
  edge, on the main menu's table or on the city's scene;
- the pictures `bg002.tga` and `bg003.tga`, from which sidebar and status bar are cut, and the ruled papers of the statistics.

A picture that fails the checks after its retry is left out, so the game shows its original pixels. The pattern
`INTERFACE` in `pc2art/generate.py` decides what belongs to the interface.

`.local/art/deferred` holds everything else made so far, with its own `index.json` in the same format. To bring a category
back, widen `INTERFACE` and build the pack again; for upscaled pictures also relax the `made` condition in `pc2art/pack.py`.

## Setup

    pc2-assets export <game-dir> .local/assets
    uv venv .local/art/venv --python 3.12
    uv pip install --python .local/art/venv/bin/python numpy scipy opencv-python-headless pillow

The deterministic upscaler is needed for templates and silhouettes: unpack
`https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-ubuntu.zip`
(sha256 `e5aa6eb131234b87c0c51f82b89390f5e3e642b7b70f2b9bbe95b6a285a40c96`) into `.local/art/tools`.

## How to resume

Run with `.local/art/venv/bin/python tools/art/art.py <command>`. Every step skips finished work, so stopping and starting
again is safe. Finished generations are kept in `.local/art/jobs` and are never paid for twice unless their template
changes.

| Command | Does | State |
|---|---|---|
| `ui` | the interface art; `--again` judges old sheets with the current checks | `gen.json`, `pieces.json` |
| `scenes --only pe_startscreen`, then `wide --only pe_startscreen` | main menu and its surroundings | `scenes.json`, `wide.json` |
| `menu` | main menu for wide windows: table without the column, cut-outs, clean column (needs `pe_startscreen` and `pe_loading` from `scenes`, and `wide`) | `menu/` |
| `pages` | everything else for wide windows (needs `menu`, the pictures of `scenes`, and the left sides of `wide`); `--only bg002` builds one scene, `--again` assembles finished ones again | `pages/` |
| `pack --variants --verify` | write both packs, check every shipped file; `--previews` draws every page at four window widths into `review/pages-*.png` | `pack/index.json`, `deferred/index.json` |
| `gen [group ...]` | deferred: ingredients, faces, people, menus, houses, furniture | `gen.json` |
| `scenes`, `wide` | deferred: other full-screen pictures and their surroundings | `scenes.json`, `wide.json` |
| `det` | deferred: upscaling of all sprites and animation frames on the GPU | `det/`, `det.jsonl` |
| `fonts` | deferred: glyphs | `glyphs.json` |

`ship DIR` copies the pack with its large pictures at 3x, still as PNG files. `bc7/` is the program that makes the pack of a release out of
that copy (`docs/packaging.md`).

Still to do for the deferred part: `gen furniture`, `det`, `ground`, and `wide` for New York (its scene in the pack does not
need it). The surroundings of the
other screens were fitted with an older version of the seam code; a new `wide` run fits them again and may have to generate
some of them once more.

## The town's objects

`pc2art/town.py` handles houses, monuments, trees and street objects; commands: `town --write`, then `.local/kandinsky.sh` for every
name in `town/kandinsky/sheets.txt`, then `town --take` and `--contact`. A drawing is a whole object: pieces in their places
(`PIECES`), walls and coloured roof of a restaurant, lit windows on top. It is redrawn as a whole
and only then cut, so pieces join and lit windows fit. Lit windows are not redrawn: they get the difference that the lights make in the original. The ground
of a sheet is one calm colour far from those of the outlines, because Kandinsky then draws clean edges that `matte` can read. `ground` darkens the corners
of original pixels that a smoother outline uncovers at the foot of a wall. `signs.py` replaces the shop names that Kandinsky misread and
letters the boards at the docks. `sway` bends the first frame of a tree into the others. `ENLARGED` names what was
turned down by eye (nothing at present); it is enlarged with Real-ESRGAN x4plus instead. `COARSE` names what the pack has at 2x instead of 3x. `LIMITS` only say what has to be looked at first. Output: `.local/art/town`.

In a worktree, `PC2_LOCAL` names the `.local` folder to use.

## Checks

- Registration of every picture to its source; more than 0.5 source pixels is a failure.
- Colour and structure compared at source size, before any correction. Then colours are corrected towards the source.
- Silhouettes come from the original coverage, never from the generated picture. Flat pictograms are the exception: their
  outline is generated and compared with the original.
- Buttons and sliders are generated assembled and cut afterwards; the repeated middle is made periodic.
- Scenes: pieces without gap or overlap, registration and tone against the original where the game shows it, tone steps at
  every join compared with the picture beside it. A step can also be a wall that stands there: look at the previews. `SKIP`,
  `AGAIN`, `BESIDE` and `NOTE` in `pages.py` record what was turned down or repaired after looking.
- Look at `.local/art/review` before accepting a new batch. `REJECTED` in `generate.py` and `pieces.py` lists what was
  turned down by eye.
