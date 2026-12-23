# High-resolution art

Builds the private art pack that `src/mirror` shows in place of the game's own pictures. All input and output lives under
`.local/art` (ignored). Nothing made here may be committed or published: it is derived from the game's art.

## What ships

`.local/art/pack` holds interface art and the main menu only, made with GPT Image 2 (through the `codex` command line).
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
| `ui` | everything that ships except the main menu; `--again` judges old sheets with the current checks | `gen.json`, `pieces.json` |
| `scenes --only pe_startscreen`, then `wide --only pe_startscreen` | main menu and its surroundings | `scenes.json`, `wide.json` |
| `menu` | main menu for wide windows: table without the column, cut-outs, clean column (needs `pe_startscreen` and `pe_loading` from `scenes`, and `wide`) | `menu/` |
| `pack --variants --verify` | write both packs, check every shipped file | `pack/index.json`, `deferred/index.json` |
| `gen [group ...]` | deferred: ingredients, faces, people, menus, houses, furniture | `gen.json` |
| `scenes`, `wide` | deferred: other full-screen pictures and their surroundings | `scenes.json`, `wide.json` |
| `det` | deferred: upscaling of all sprites and animation frames on the GPU | `det/`, `det.jsonl` |
| `ground`, `fonts` | deferred: city ground at 2x, glyphs | `ground/`, `glyphs.json` |

Still to do for the deferred part: `gen furniture`, `det`, `ground`, and `wide` for New York. The surroundings of the
other screens were fitted with an older version of the seam code; a new `wide` run fits them again and may have to generate
some of them once more.

## Checks

- Registration of every picture to its source; more than 0.5 source pixels is a failure.
- Colour and structure compared at source size, before any correction. Then colours are corrected towards the source.
- Silhouettes come from the original coverage, never from the generated picture. Flat pictograms are the exception: their
  outline is generated and compared with the original.
- Buttons and sliders are generated assembled and cut afterwards; the repeated middle is made periodic.
- Look at `.local/art/review` before accepting a new batch. `REJECTED` in `generate.py` and `pieces.py` lists what was
  turned down by eye.
