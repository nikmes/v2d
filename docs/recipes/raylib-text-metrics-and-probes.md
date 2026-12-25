# Recipe: raylib 6.2 text metrics + text probe design

**When** implementing raylib-compatible `DrawTextEx`/`MeasureTextEx` or proving text
rendering on hardware with fixed pixel probes.

**Steps**

1. Pin the semantics from raylib 6.2 `rtext.c`: scale = `fontSize / baseSize`;
   advance `advanceX*scale + spacing` (spacing not scaled) or `recs.w*scale + spacing`
   when advance is 0; newline adds `fontSize + textLineSpacing` (default 2); glyph quad
   dst = `pos + offset*scale - padding*scale`, size `(w + 2*padding)*scale`; src = inner
   rect expanded by padding; `MeasureTextEx` width = longest line's advances × scale +
   `(codepoints-1)*spacing`, height = `fontSize` + line steps; `DrawText` clamps size
   ≥ 10 and uses spacing = size/10; `DrawFPS` = `"%2i FPS"` size 20, LIME/ORANGE/RED.
2. Compute probe coordinates on the **host** from stb_truetype + the committed font:
   centre a U+2588 (full block) glyph on a probe (`pos = probe − (offset + w/2)*scale`,
   `pos = probe − (offset + h/2)*scale`), check the bitmap coverage under the probe and
   a ring around it are 255; for orientation use an asymmetric glyph such as `'F'` at a
   large base size and pick a position where the probe reads 255 upright and 0 when
   vertically flipped (see `text_font_loading`: base 128, drawn 256 at (660,200)).
3. Predict the packed word including blending: opaque red → `0xFF0000FF`; white alpha
   128 over bg (20,20,30) = premultiplied `128 + bg*(127/255)` → `0xFF8F8A8A`;
   white opaque × coverage 128 → `0xFF808080`.
4. Verify on hardware: every probe in the shutdown `framebuffer check` / `extra` lines
   must equal the prediction; also log `MeasureTextEx` values (e.g. multiline height
   `fontSize + n*(fontSize+spacing)`), fps and `text:`/`textures:` lines.

**Verify** — `text_simple`: `0xFF1E1414 / 0xFF0000FF / 0xFF00FF00 / 0xFF1E1414 /
0xFF8F8A8A / 0xFF1E1414`; `text_unicode` multiline `92.0x72.0`; `text_font_loading`
orientation probe `0xFF0000FF`; `text_soak` counters stable for 3600 frames.

**Pitfalls** — don't guess probe pixels from glyph ink shapes (anti-aliasing/offsets);
remember `Font.recs` width is the inner bitmap, not the advance; `glyph.offsetY`
already includes the scaled ascent (y offset from the line top); a glyph's quad
includes padding pixels (zero coverage) so "measured width == quad width" only holds
for advance/offset-consistent cases, not in general; `DrawFPS` colour depends on
`GetFPS()` sampling so test it with a stubbed `GetFPS` on the host.
