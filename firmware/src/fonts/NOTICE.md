# Font & art attribution

`font_tiempos_56.c`, `font_styrene_48.c`, `font_styrene_28.c` and
`font_mono_32.c` are bitmap conversions vendored from
[clawdmeter-plus](https://github.com/sorryhumans/clawdmeter-plus) (`firmware/src/`),
with their footers mechanically patched from `lv_font_conv`'s LVGL 9 output down
to LVGL 8.4 — the glyph cache was added back and the v9-only `lv_font_t` fields
dropped. Diff against upstream to see the change.

## Tiempos and Styrene — commercial, and shipped anyway

**Tiempos** and **Styrene** are commercial typefaces by
[Klim Type Foundry](https://klim.co.nz/), used as Anthropic brand fonts. **They
are not licensed to this project.** Klim's licence is with Anthropic; it does not
extend to third parties, and using Anthropic's service does not confer it.

I decided to ship them anyway, and it's worth being upfront about why:

- The same bitmaps are already published by upstream clawdmeter-plus.
- The device exists solely to display Anthropic usage data, so the brand faces are
  the *point* rather than an incidental convenience.
- Substituting open faces was considered and rejected. The UI is a pixel-exact
  match of clawdmeter-plus at the 368×448 breakpoint — different metrics would
  break exactly the thing the design is for.
- The realistic downside is a takedown request, answered by deleting three files.

**If you are a rights holder and would like these removed, open an issue and I
will delete them.** In the meantime, if you want a cleanly redistributable build,
the regeneration recipe is below.

`font_mono_32` is **DejaVu Sans Mono** (Bitstream Vera derivative, free licence).
That one is redistributable as-is and does not need replacing.

## The Clawd logo

`../icons/clawd_logo.c` is the Clawd pixel logo from clawdmeter-plus, converted
from planar RGB565A8 to LVGL 8 interleaved true-colour-alpha. Upstream's code is
MIT but its README explicitly excludes the mascot artwork from that grant, so this
file ships on the same footing as the fonts above: with attribution, and removable
on request.

## Regenerating with open-licensed faces

**Every generated `.c` file carries the exact command that produced it**, on the
`Opts:` line of its header comment. Verbatim, with upstream's absolute paths
trimmed:

```
font_tiempos_56.c   --font TiemposText-400-Regular.otf  -r 0x20-0x7E  --size 56
font_styrene_48.c   --font StyreneB-Regular.otf         -r 0x20-0x7E  --size 48
font_styrene_28.c   --font StyreneB-Regular.otf         -r 0x20-0x7E  --size 28
font_mono_32.c      --font DejaVuSansMono.ttf                         --size 32
                    -r 0x20-0x7E,0xB7,0x2026,0x2722,0x2733,0x2736,0x273B,0x273D
```

All four also pass `--format lvgl --bpp 4 --no-compress --lv-include lvgl.h`.
The extra `font_mono_32` codepoints are the spinner glyphs (see `fonts.h`).

So a redistributable build needs **three files, two faces** replaced:

| File | Commercial face | Open substitute |
|---|---|---|
| `font_tiempos_56.c` | Tiempos Text Regular | **Noto Serif** Regular (SIL OFL) |
| `font_styrene_48.c` | Styrene B Regular | undecided — Inter is the closest open grotesque |
| `font_styrene_28.c` | Styrene B Regular | same as above |
| `font_mono_32.c` | *(none — DejaVu)* | keep as-is |

Install the tool with `npm i -g lv_font_conv`.

**Two things to check when doing this, neither of which I've verified:**

1. **The tool's output format version.** These files are LVGL 8 — note
   `.cache = &cache` in `font_dsc`, and the absence of the v9-only `lv_font_t`
   fields. A current `lv_font_conv` may emit LVGL 9 format, which is what forced
   the footer patching the first time. Check the output before assuming it drops
   in.
2. **Layout will shift.** Noto Serif and Inter do not share metrics with Tiempos
   and Styrene, so `line_height`, baselines and advance widths all change. A build
   with substituted faces **will not be pixel-exact**, and the layout constants in
   `ui.cpp` will need retuning by eye. That is a real cost, not a formality.
