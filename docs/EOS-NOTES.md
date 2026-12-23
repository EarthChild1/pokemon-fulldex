# Pokémon Mystery Dungeon: Explorers of Sky — notes

Findings behind Explorers of Sky's support, with the command or log line each rests on. Unconfirmed
points are marked as such.

## The ROM

- Game code **`C2SE`** (North America), read from bytes 0x0C-0x0F of the owner's ROM (`[launcher] ...
  (game code C2SE)` in the app's log). Not `C2AE` as sometimes assumed.
- Symbols: [pmdsky-debug](https://github.com/UsernameFodder/pmdsky-debug) at commit `80f28e0`, version `NA`
  (its `symbols/` folder is MIT, © 2022 UsernameFodder).

## The headless harness

Built in WSL (Ubuntu 24.04, WSL1) into `build-native-pmd/` (git-excluded), with `ninja -C build-native-pmd ssrecomp`.
A run:

```
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build-native-pmd/ssrecomp <rom> --headless --no-save --jit \
  --funcs tools/pmd/C2SE.txt --state-load <state> --relative --frames N --input <script> \
  --shot-dir <dir> --shot-at a,b --shot-raw --shot-layers --compose 1600x720
```

Scripts: `<first> <last> KEY...` or `<first> <last> touch x y` (bottom screen coordinates). Reaching the
first dungeon from a new game: A every 16 frames; at the personality test **hold** the bow
(`0 900 touch 128 83`); at the naming screens `UP, A, START, A` every 64 frames (the Yes/No question
defaults to No). The first dungeon (Beach Cave) starts about 24800 frames after power-on.

Diagnostics added for this work (environment variables, off by default):

- `SSR_BGMAP_DUMP=1`: with each screenshot, `bgmap_<frame>_<unit><bg>.png` (every tiled layer's whole map
  as video memory holds it, transparent pixels magenta) and a log line with DISPCNT, BGCNT, scroll, the
  windows, BLDCNT and master brightness.
- `SSR_VRAMW=0xLO-0xHI` (used for the findings below, then removed: it was a hook on every ARM9 write in
  melonDS's `NDS.cpp`; commit `316669c` and before have it): logged the ARM9 pc, lr, a stack scan for return
  addresses, and (for a DMA) the source address of writes to that range of video memory or main RAM.
- `SSR_PMD_WIDE=0`: leaves the game's drawing alone (pmdwide.h).
- `SSR_WIDE2D_DEBUG=1`: prints, for line 100, each layer wide2d.h considers.

## How the game draws (settled)

| Scene | Played on | World | Other screen |
|---|---|---|---|
| Dungeon | bottom (engine A) | BG3, 512x256 map, 16 colours, scrolled with the camera; BG2 512x256 the tile grid (only while shown); sprites (OBJ) | the player's choice: controls, team, log, map; BG0/BG1 256-colour text layers |
| Ground (towns, cutscenes) | bottom | BG3 + BG2, 512-wide maps; one tall scene over both screens | the upper half of the same scene; windows when a menu is up |
| Personality test | bottom: its opening lines and the questions with their answers (windows); top: the result | the same moving backdrop on both | the top screen's backdrop; the bow (touch) at the end |

Evidence: `--shot-layers` (`layers_046040.png`: the floor yellow = BG3), `[bgmap] frame 46040 unit A dispcnt
C0211F18 bgcnt 0001 1B80 5C12 5E1B`. BG0 is the 3D layer; in dungeons BLDCNT is `3E41`, EVA = EVB = 8: the
3D layer blended at half over the others. The dark outside the lit room is translucent black 3D polygons
over the floor (not a window: both windows are off).

UI (text windows, the HUD line, the message log) is on BG0/BG1 with 256x256 maps and extended palettes;
world layers are 512 wide. wide2d.h uses that difference.

## A new game's first screens (the black view, task 1.1)

Reported on the phone: a fresh New Game "stays black" (the touch controls over a black view); a loaded save
plays. Reproduced on the Android emulator (x86_64 build) and in the headless harness from power-on.

- **Cause.** The personality test (`PersonalityTestFrameUpdate`, mode Quiz) opens with lines of text on the
  **touch** screen while the top screen is black (`raw_001350`: "This is the portal that leads to the
  world..."; `raw_001550`: "Before you depart for adventure, you must answer some questions."), then asks
  its questions in windows on the touch screen over a backdrop shown on both (`raw_002100`). `PmdFuncs::
  LargeScreen` put the top screen large for the whole test and the generic composer shows the other screen
  only as a panel of text (`pmdPanel`, the top screen's UI layers), so the view was black, then a backdrop
  with no question. The game was running and waiting for A (`[pmd] frame 1221: personality test`, frames
  advancing, `[widefill] ... palette not up yet` for the black top screen).
- **Not a regression.** The same black view at `68d995a` on the emulator (`eos-b68`); the phone's run of
  `68d995a` (`phone-s7`) got through by pressing on blind (personality test from frame 5475 to 8557). No
  first bad commit: the behaviour is as old as the mode rule (`06f79df`).
- **Fix** (`d2df393`, `3f1e848`). In the test, the large screen is the one with the game's windows
  (`PmdFuncs::WindowScreen`, from `WINDOW_LIST`: engine 0 for the questions, engine 1 for "Your aura is..."; the
  top one wins while both are up); with no window, the screen shown stays unless it is blank and the other
  is not (`ActivityFocus::LargeUnlessBlank`), which shows the opening lines.
- **Hypotheses from the task, with the evidence.** H1 regression: rejected (black at `68d995a`). H2 frames not
  published: rejected (the touch screen's lines are in `raw_*`, the composed frame is the top screen's black;
  `[trace] ... drawn 1`). H3 worker stall: rejected (frames advance; the black stays with `SSR_WIDE_FILL=0`).
  H4 scene not recognised: partly: recognised (Quiz), but the screen it implied was wrong. H5 fast forward:
  rejected (the ">>" is the touch controls' button; `fast_lock=0`; the headless run with `fast_lock=1` the
  same). H6 first-time files: rejected (`save ... 0 bytes` on the phone's runs that played on).
- **Tests.** `tests/test_generic_game.cpp` (the rule, ROM-free); `tests/test_eos_new_game.py` (needs
  `SSR_TEST_EOS_ROM` and `SSR_TEST_BINARY`): from power-on, the composed view at frames 1350-1550 shows the
  lines, and at 1900 and 2100 a question's box; failed before each fix, passes after.

## The dungeon floor beyond the screen

The BG3 map holds only what the screen shows plus a few columns (dump at 46040: columns 72-368 filled,
scroll 104). The map is copied each change by DMA from `0x021B6EE0` (`SSR_VRAMW` on `0x0600F000`), and that
buffer is written by an unnamed helper at `0x0200B458`/`0x0200B470`, called through `0x02051D8C` from three
unnamed routines in overlay 29 (stack scan: `UpdateCamera+0x320` → `0x233711C` → `0x2051D8C`):

- `0x02336F4C` draws the whole view: 33 columns from the camera's x >> 3, 27 rows (many callers: a new
  floor, a jump of the camera). The pmdsky-debug name at this address range is `UpdateTrapsVisibility`,
  which looks like a misattribution; the code is the full redraw.
- `0x0233711C(dx, dy)` draws one column at camera x + dx, called from `UpdateCamera` with dx 255 (moving
  right) or 0 (left).
- `0x023372A4(dx, dy)` draws one row of 33 columns, called from `UpdateCamera` with dx 0.

Tables at `0x02352B9C` (column mod 3) and `0x02352D58` (column div 3, the dungeon tile), indexed by column
+ 30, run to column 191: with 12 extra columns each side they reach exactly the floor's last tile for any
camera on a 56-tile floor, and `GetTile` (`0x023360FC`) returns the default tile off the floor.
The map is 64 columns: 33 + 2 × 12 = 57 fit.

`frontend/pmdwide.h` changes 11 instruction words (listed there with their original values) so all three
draw 12 more columns on each side. Each word is checked before it is changed; the change is made again
each time the overlay loads (`[pmdwide] frame 24770: dungeon floor drawn 12 columns wider on each side`).
Measured: the map then holds 456 of 512 columns (57) on every sample in the first floor.

Only the map's off-screen columns change: the DS screen is identical, and no game data is read
differently. The first dungeon was reached at the same frame (24803) with and without the change.
(Not yet done: a `--hash-every` comparison of main RAM outside the map buffer over a scripted walk.)

## Drawing the wide view (wide2d.h)

Beside the screen: every 512-wide layer that shows at that edge of the screen on that row (so the grid,
left stale beside the screen when hidden, is not continued), sprites past the edges (9-bit X), the
line's scroll and brightness, the frame's palettes. A translucent cover over the world at the screen's edge
(measured on the 4 outermost world pixels against the bare world: a black or white cover of some weight)
is carried on beside it: this continues the dungeon's darkness. In ground mode the layers come from the
game's maps in RAM (below).

Known limits:

- The darkness is continued per row from the screen's edge: past a room's wall the floor beside the
  screen is lit where the game would darken it. The exact shape needs the 3D layer drawn wide (the game's
  darkness polygons; `GPU3D_Wide`), not done.
- Sprites beside the screen: the game only shows monsters within 6 tiles of the camera
  (`IsPositionVisibleAndOnScreen`), 144 px, against 171 px at 16:9. Not changed yet.
- Rotating, bitmap and 256-colour layers, mosaic and alpha blending between layers are not drawn beside
  the screen.

## Towns, cutscenes, the intro and the title (pmdground.h)

The refinement prompt's hypotheses, checked against this branch:

- **C1 (the game fills only near the camera): confirmed, and the cause of the seams.** Ground mode keeps
  each map whole in main RAM as 3x3-tile chunks and its renderer (overlay 11 `0x022EED98`) copies a
  window of 12 x 9 chunks (36 x 27 tiles) into the hardware map from column 2; the rest is never written
  (`SSR_VRAMW` on the map buffer `0x02143920`, DMA'd to `0x0600F000`: writes only from that function and
  the tile animator). The plain strips (16 to 32 px) were two layers scrolled differently (BG2 20, BG3 32
  in the meadow) ending at different columns of that window.
- **C2 (mirroring): confirmed**, it was this branch's own fill (wide2d.h, `b6527f1`): every row reflected
  about the last column with anything drawn. Removed; a cell-by-cell mirror is now widefill.h's last resort.
- **C3 (per-line effects only in the centre): not the cause here.** wide2d.h already uses each line's scroll
  and brightness (`LineScroll`, `LineBlend`); the streaks were the fills. No scene in the intro set uses
  per-line scroll changes on the world layers (checked with `SSR_BGMAP_DUMP`).
- **C4 (frame mismatch): not found.** The margins are drawn synchronously from the frame just emulated
  (Android does not use the pipeline); the detector below finds no margin/centre brightness jumps outside
  the Chunsoft logo (a composer slide, see known limits).
- **C5 (fixed inset): confirmed**, fixed below.

Reading the game's maps: `GROUND_STATE_MAP` (`0x02324CC0`) and `GROUND_STATE_WEATHER` (`0x02324CC4`) point to
`struct ground_bg`; the renderer state is at +0x210 and +0x264 (stride 0x54, longer than pmdsky-debug's
28-byte `map_render`). Measured with `SSR_PEEK` in the meadow (frames 2340-2700) and the stone room:

| Offset | Meaning | Meadow | Stone room |
|---|---|---|---|
| +6 (byte) | map repeats across (`wrap_around`) | 1 | 0 |
| +8, +C | width, height in chunks | 16, 16 | 60, 40 |
| +10, +14 | width, height in pixels | 384, 384 | 1184, 768 |
| +1C, +20 | chunks' tiles, layers 0 and 1 (9 u16 entries a chunk) | | |
| +24, +28 | chunk maps, layers 0 and 1 (u16, 64 a row) | | |
| +34, +38 | camera pixel | 83..233, 184 | |
| +44, +48 | window's first chunk | 3..9, 7 | |
| +4C, +50 | hardware scroll | | |

A layer is used for a hardware background only while its entries match 98% of the 36 x 27 window the
game drew (every frame). Map pixel for hardware map position (sx, sy): (cx*24 - 16 + sx, cy*24 + sy).
Where the picture really ends (a map that does not repeat, or blank tiles to the end of the view), it is
carried on with its own art (widefill.h, below). The soft colour of its last 8 columns (7 rows around next
to it, 49 rows around 24 px out) is now only the fallback: before a fill is ready, and where the map in RAM
cannot be trusted this frame.

## Carrying a picture on past its end (widefill.h)

The owner's second batch of screenshots: every frame whose sides read as stretched colour was a fixed
painting the game drew no wider than the DS shows (coastal panorama, treasure scene, dark forest, night
fountain, green clearing, title cave). All of them are ground mode with a source in RAM (`SSR_BGMAP_DUMP`
at frames 900, 1700, 2120, 5100, 5500: maps 45x72, 66x24, 39x72, 33x72, 39x42 tiles, none repeating),
so the fix is in one place.

- **The fill is a map of cells, not colours.** For each 8x8 cell beside the picture, which cell of the
  picture is shown there (`Wide2D::Fill`). Each frame wide2d.h draws that cell through the layer as
  usual: the frame's palette, tile animation, scroll, brightness and fades apply exactly as on the
  screen, and pixels stay on the 8-pixel grid, never blended.
- **How cells are chosen** (texture continuation, after Ashikhmin's coherent synthesis): outwards one
  column at a time, top to bottom, each new cell is a picture cell whose own inward neighbour has the same
  facing column as the cell placed inward of it, and whose own upper neighbour has the same bottom row as
  the cell placed above (sum of |dR|+|dG|+|dB| over those 16 pixels). The cell that continues the same
  stretch of art matches exactly, so whole stretches carry on together. Only rows within 6 cells
  (`kRowReach`), so sky stays sky. The same cell beside or under itself costs extra (`kRepeatCost`): it
  read as stamped lines of stars. Ties: a hash of the map, so a map always gets the same fill.
- **Mirror (tier D)** is in the same search at a fixed cost per pixel (`kMirrorCost` 54): it wins only
  where no cell of the picture fits. Over the intro, 0 to 15% of cells (most maps under 2%).
- **Pictures stacked in one map.** A tall map can hold several pictures one above the other (the
  night fountain, 312x600; the island, 312x720), separated by blank rows; each run of rows with art has its
  own columns, and cells come only from the picture being continued.
- **Objects over a picture** (the treasure scene's items, BG2 over BG3 with its own map): a layer drawing
  in under 55% of its picture's cells with another source layer behind it is left clear beside the
  screen (`kClear`), so the picture behind shows; copies of the items read as debris.
- **When it is built.** Once per map, on a worker thread, from a copy of main RAM, the layers' tile
  graphics and the palette (2 to 40 ms on the PC; under 10 ms for most maps). Key: a hash of the map's
  chunk tables, plus a sample of the tiles' pictures in video memory: full-screen paintings number their
  tiles the same way, so two scenes can share a map and differ only in video memory. Two samples count as
  the same scene unless more than a quarter differs, so animated tiles (the waterfall) do not rebuild it.
  The last 6 maps are kept. A palette still black at build time (under 3 colours) is retried 15 frames on.
- **Checked against the screen every frame, per layer** (wide2d.h). On up to 576 points of the screen
  where the layer is in front, its source must give the screen's colour (within 12 per channel). Below
  90%, the game's window moved on by a chunk is tried: offsets 0 or ±24 across and down, the best used
  (measured over the whole intro: every real mismatch was a whole chunk, and the two layers of a scene
  can be a chunk apart on different frames; the earlier free search found wrong offsets on the waves).
  A layer under 70% at all of them is not used from RAM that frame (`[wide2d] safety: ...`, at most once
  a second) and nothing of it is drawn beside the screen; a layer that matched the frame before and
  still matches 45% keeps last frame's offset once (the waterfall's tiles are changed in video memory
  after the frame is drawn, every 9 frames: it dropped out for a frame each time).
- **Pictures side by side.** The Nintendo, Pokémon Company, copyright and Chunsoft screens are one
  792x384 map, a 3x2 grid of 264x192 screens; at the Chunsoft logo the left side showed the white screen
  next to it. A boundary between pictures is a cell column where all but one of the 8 pixel rows change
  sharply and the 32 px either side differ on average by 120 (of 765), on a run of 8 cell rows or more,
  leaving pieces at least 28 cells wide. Rows with the same boundaries form pictures; the one under the
  screen's middle (`ChunkSource::viewTx`) is the one continued.
- **Plain pictures.** A picture 85% or more calm cells of its most common colour (the logo and copyright
  screens) is continued with such cells only: anything else beside it was pieces of its letters. A
  smooth gradient (Dialga's sky) is not "plain" and keeps its clouds. (Penalising busy cells everywhere
  was tried and dropped: it kept the trees out of the island's water too.)
- **Transparency** counts in the matching (64 per pixel where one side has art and the other only the
  backdrop): the treasure scene's dark painting no longer runs into a black strip.
- **Groups and sticky fills.** Layers of one size and placement are one picture (the forest's foliage
  and its dark come from two renderers); layers grouped the frame before stay grouped while their
  windows are a chunk apart. A layer keeps its last fill for 30 frames while its own map and tiles are
  the same, so a frame where a layer is missed or the grouping changes does not drop the fill.
- **The cover** (a black or white overlay carried on from the screen's edge, made for the dungeon's
  darkness) is, in towns and cutscenes, one value for the whole side: the median of the rows. The game
  fades those scenes with an overlay, the same on every row, so the sides fade with the screen; the
  island's light rays, different row by row, painted bands when carried on row by row.
- **Past what can be drawn** (no fill yet, a distrusted layer): the picture mirrored about its last
  column, fading toward its edge's soft colour (to 60% at 96 px). The soft colour alone read as streaks.

Frame by frame (18 November): the whole intro (9000 frames, every frame composed, `--shot-every 1`,
`SSR_WIDE2D_TRACE=1` for each frame's fill and check state) through `tools/pmd/check_temporal.py` (sides
that jump on a still screen, one-frame flickers) and `check_margins.py`. Temporal flags, first run to
last: 137, 74, 34, 30. Of the 30 left, 24 are the "Pokémon Mystery Dungeon" logo, a game sprite, flying
in from beyond the screen (correct), and 6 the fountain-to-island white burst (frames 3435-3441), of which
one frame (3437, the flash's peak) still shows blocks at the right. Safety activations: 23, then 10, then
1 (3437). `check_margins.py` flags left: dark art carried on as dark (treasure scene's right, the forest),
the fountain's dark frames, the main menu's fade.

Diagnostics: `SSR_WIDE_FILL=0` (off), `SSR_WIDE_FILL_DUMP=<dir>` (each map built, with its fill on both
sides, `fill_<w>x<h>_<seed>.ppm`; mirrored cells tinted red, rows of no picture blue),
`SSR_WIDE_FILL_DEBUG=1` (key and tile changes every 10 frames), `SSR_WIDE2D_TRACE=1` (per frame: each
layer with a fill F or a map without one S, and the check: matched samples, offset or SAFETY),
`SSR_WIDE2D_VERIFY=1` (how many on-screen
world pixels the drawing disagrees with), `SSR_BGMAP_DUMP=1` now also writes `srcmap_<frame>_<unit><bg>.png`
(a layer's map in RAM drawn with the tiles in video memory). Test: `tests/test_widefill.py` (synthetic
maps: a periodic texture continued exactly in step, the same fill every time, objects left clear, stacked
pictures kept apart, two screens side by side cut apart with the one in view continued, wide2d.h drawing
through the fill).

Not done from the immersive-widescreen prompt, and why:

- Tier B (scroll memory) adds nothing in ground mode (the whole map is in RAM, tier A) or in the dungeon
  (pmdwide.h has the game draw the columns). Not built.
- The 3D layer is still not drawn beside the screen (the dungeon's darkness past room walls; Dialga).
- Scene profiles and the contact-sheet lab: the dump above is the start of the lab; no per-scene settings
  yet. Procedural extras (stars, fog): not started.

## The panel (generic_scene.h, pmd.h)

`WINDOW_LIST` (`0x022A88DC`, 20 x 0xE0): bytes 4-7 x, y, width, height in tiles, byte 8 the engine (0 = A),
byte 0xB6 non-zero while shown (`valid`). Confirmed with `SSR_PMD_WINDOWS=1` in the dungeon: idle, only the
top screen's help (`1:16,16-240,176`); with the menu open, `0:16,16-64,112` (the menu), `0:16,128-240,176`
(the team box) and `0:88,32-240,48` (the floor name), exactly as drawn; the hidden message box has 0xB6 = 0.
SECOND SCREEN SIZE (30-100%, default 60%: 0.3 of the DS screen, 290 x 215 px at 1600 x 720). The panel fades
out in 7 frames when a window on the large screen, 8 px larger, reaches it, and back in 11 frames after none
has for 10. At 20:9 the panel lies wholly in the margin (x 261-338 of the 426-px view), so the dungeon's
windows never reach it; at 16:9 it overlaps x 219-256 and steps aside for the menu (checked).

Two signals, either enough (task 1.5): the window list (`PmdFuncs::Covers`) and the picture
(`PmdFuncs::WindowPixels`: under the panel, widened by 8 pixels, at least 6 rows with 12 or more pixels in a
row of a window's dark neutral body, about 0x20 a channel). The HUD line has no body and the floors are not
neutral grey, so neither counts (`tests/test_pmd_panel.cpp`, synthetic). Checked headless from a dungeon
state at 16:9 (1280 x 720): the panel is in while idle, steps aside with the menu open (46027) and is back
after it closes (46204 + 11 frames); at 20:9 it is never covered. The panel's place for 20:9, 16:9 and
16:10 at 30, 60 and 100 percent is in the same test.

## The naming screen's flicker (the partner's nickname)

What the owner saw on the phone: on "What is your partner's nickname?" the picture jumped between two
layouts about twice a second until START: the controls' help large in the middle with the keyboard as a
small panel in the corner, and the help moved left with the keyboard large beside it.

Found headless (new game from power-on, input stopped at frame 5360, idle on the keyboard; `SSR_PMD_PANEL=1`):

- The large screen never changed (top, the personality test's rule), and the panel's cover never changed
  (0 at 20:9). The mode never left "personality test". So none of the four first guesses: not the window list
  (H1), not the two cover signals (H2), not the large screen's decision (H3), not the mode (H4).
- What changed was the world beside the screen. `PmdGround::Find` found 2 layers, then 1, then 0 for 20 of
  every 48 frames. Without the world, the composer has no room for the keyboard in a bar, so it slid the
  top screen left and put the keyboard beside it (the slide, 14 frames: the burst in the videos); when the
  world came back the slide snapped to 0. 14 changes in 320 idle frames, 2.5 a second.
- Why: with a per-layer log, at frame 5383 the renderer's window chunk (+0x44) went from 4 to 5, and the
  hardware map then matched 360 of 972 entries until frame 5405, when it matched all 972 again at chunk 5.
  The game moves the window's chunk about 22 frames before it copies the new window into the hardware map;
  its backdrop moves a chunk every 48 frames. Until the copy, the hardware map holds the window a chunk back.

The fixes:
- `046e388` `PmdGround::Find` tries the window the game names, then the one a chunk to each side (same 98%
  check), and draws from the one the hardware map holds. Idle on the naming screen: 0 changes in 320 frames.
  Over a new game to the first dungeon the world goes away 49 times instead of 59 (the ten fewer all in the
  personality test; the rest are scene changes, in pairs). The intro's 9000 composed frames are the same byte
  for byte.
- `cb32e46` The keyboard is a mode of its own (`GetKeyboardStatus`, arm9 `0x02036CD4`, runs every frame it is
  up), played on the touch screen: it is where the player is. Before, the help was large and the keyboard a
  panel too small to read at 20:9, and at 16:9 not shown at all (the help's window lies under the panel's
  place, so the panel stepped aside for the whole screen). Now the keyboard is large from the first frame to
  the last, the help a panel at 20:9 and out of the way at 16:9 (it would cover the name). The mode is seen
  only on the two keyboards of a new game (the partner's nickname and the player's name on the beach).

Decisions:
- The world beside the screen has no hold of its own (unlike the panel's 10 frames): its cause is fixed, and
  a hold would keep a world on screen that the game no longer draws when a scene really changes.
- The two cover signals (the window list and a window's body in the picture) stay one decision: they are
  joined (either) into one value before the panel's hold, so they never drive the panel with two answers.
  On the naming screen they agree throughout (20:9 never covered, 16:9 covered while the help is large; with
  the keyboard large, not covered at 20:9). The window list is the game's own word; the picture was added in
  task 1.5 so that the panel does not rest on one signal (no window the list misses has been seen yet). A
  cover flipping every frame keeps the panel out until it has been clear for 10 frames
  (`tests/test_pmd_panel.cpp`).

Found on the way, in the owner's videos frame by frame (both margin checkers on every frame at 1280 x 576):
- The sides black, or a band, for a frame as a scene changes its backdrop. The renderer names the new map a
  frame or two before the hardware has it, while the screen still shows the old one. `34ab2eb`: last frame's
  source is kept while the hardware still holds exactly what it gives. Headless all such drops fall on black
  frames (41 instead of 49 over a new game); on the phone the presses land on other frames.
- "Waaaaah!" over the fade to white after the personality test: the box mirrored into the left margin. The
  plain-picture rule leaves out rows through a window's dark grey body, but the fade made the body lighter
  than that grey. The grey is now taken as the line's master brightness left it (`tests/test_eos_fade_box.py`:
  101 apart beside the box before, the fade's one colour after).

Tests: `tests/test_pmd_ground.cpp` (synthetic maps), `tests/test_pmd_panel.cpp` (the oscillating cover, the
keyboard's mode, the table), and `tests/test_eos_naming.py` (your ROM, headless, at 1600 x 720 and 1280 x 720:
idle on the nickname screen 420 frames, the large screen, the world and the slide never change, the panel
never fades out and back).

## The side fill against the owner's design (audit, task 1.3)

Read from the code at `c44521e` (not from the notes). Built: done as designed. Partly: what is there and what
is missing. Not built: nothing of it yet.

| Item | State | Where, and what is missing |
|---|---|---|
| Tier A, real game data | partly | Dungeon floor 12 columns a side (`pmdwide.h`, overlay 29 patched); towns, cutscenes, intro and title maps from main RAM (`pmdground.h` `PmdGround::Find`, `Wide2D::ChunkSource`), checked against the screen every frame at the chunk offsets (`Wide2D::Render`, `score`). Missing: sprites the game culls 6 tiles from the camera; the 3D layer beside the screen (dungeon darkness). |
| Tier B, scroll memory | not built | Nothing keeps columns that scrolled out of view. |
| Tier C, per-layer extension | partly | `widefill.h`: texture continuation from the picture's own 8x8 cells (neighbourhood matching, rows near their own, the scene's hash breaking ties, built once per map on a worker thread, last 6 maps kept); the cells are named, so the palette, animation and brightness are the frame's. Missing: a rule per layer (layers are grouped into one picture and continued alike); colour or gradient continuation, periodic tiling and silhouette extension as rules of their own; a confidence per column for a selector; anything for layers with no map in RAM. |
| Tier D, smart mirror | partly | Two mirrors: the cell mirror in `widefill.h` (`kMirrorCost`, where no cell fits) and `MapEnd` in `wide2d.h` (mirrored about the last column, fading to the soft colour of the last 8 columns, 96 px out). Missing: seeded per-region offsets, a feathered seam, blending into tier C; text and windows are mirrored as well (P1). |
| Selector | not built | The source is fixed by order: map in RAM, else the fill, else `MapEnd`. No per-column score, no blend band where the source changes, no hysteresis (only the fill kept 30 frames, `kStickyFrames`, and one graced frame of the RAM check). |
| Scene profiles, generic derivation | not built | |
| Authoring lab (contact sheets) | not built | |
| Procedural extras | not built | |
| 1. Ambient safety layer, logged | partly | `safety` is logged when a map in RAM does not give the screen (at most once a second, without the scene, column or reason); the side then keeps to what the game drew, with no blur layer under it. |
| 2. Cross-fade, backdrop start, clear on size change, never partly filled | partly | Each frame's margins are drawn whole (`out` resized and written in full). When `Render` gives up (no world layer), the composer switches to its bars at once: no cross-fade; nothing starts from the scanline's backdrop. |
| 3. Frame tagging | partly | Not pipelined (Android, PC, headless) the margins are drawn after the frame from the same console state as the screen beside them. Pipelined (`SSR_PIPELINE`, the Switch by default) not checked; no serial is compared. |
| 4. The game's darkness | partly | A black or white cover measured on the screen's 4 outermost world pixels and carried on, per row in dungeons (`coverA`). Not the game's own lighting; the dark beyond the room walls is the 3D layer, not drawn beside the screen. |
| 5. Per-scanline effects | partly | Per line: scroll, the brightness effect (BLDCNT effect 2/3 with EVY) per layer, master brightness. Missing: alpha blending between layers (effect 1), windows beside the screen, mosaic. |

Problems seen on the emulator (21 Nov) that the work has to remove:
- P1. Text mirrored into the sides: the personality test's opening lines ("erofeB"), the Bow's text box.
- P2. The personality test's backdrop: a hard seam at the 4:3 edge, the sides out of phase and brighter; in
  the Bow step flat horizontal stripes.
- P3. The beach at sunset (bubbles): a black vertical strip near the right edge, the row of clouds beside it
  at another height.

## Checks and timings

- `python3 tools/pmd/check_margins.py <dir>`: over composed 1600 x 720 frames, flags black blocks next to
  the screen, brightness jumps between the margin and the screen's edge, flat stretches (`flat`: the
  margin one colour across while the screen beside it has detail, over a quarter of the rows), visible
  mirroring and straight vertical seams. Intro, 9000 frames every 20 (450 frames), with `--bench-compose`
  (the fill needs consecutive frames): before widefill.h 64 frames flagged (flat on the forest, the
  clearing, the treasure scene ...); after, 22: the Chunsoft logo (340-460, the composer's slide), the
  treasure scene's and forest's right side (the art is dark there: dark carried on, correct), one frame of
  the fountain (dark), and the main menu's fade (7680-7700).
- `[wide2d]` in the log every 300 frames: drawing the margins. PC (WSL1), 20:9 (86 columns a side): dungeon
  mean 0.67 ms, worst 1.13 ms; cutscenes mean 0.9 ms, worst 1.9 ms. With the fill and the check against the
  screen: cutscenes mean 1.0 to 1.5 ms, worst 5.6 ms (frames searching an offset). Building a fill (worker
  thread, not in the frame): 2 to 40 ms. Phone: pending.

## The picture (generic_scene.h, pmd.h)

`PmdFuncs` (pmd.h) names the mode from functions in `tools/pmd/C2SE.txt`. Dungeon, its menus and ground mode
make the bottom screen large (the earlier build had the dungeon's top screen large, which put the controls
page in the middle: the owner's symptom S1); the personality test the screen with its windows (see "A new
game's first screens"). In a dungeon (with the change
made) and in ground mode the world fills the view (`Scene::wide`, a placed `WideImage`), and the top screen
is a framed half-size panel in the top right corner while it has text or windows on it.

## The PC build (Windows and Linux)

Every place a DS game must be known to the PC all-games download (`tools/pc/build_all.sh`,
`frontend/pc_launcher.cpp`), read on this branch. Black 2 (`IREO`) and Platinum (`CPUE`) for comparison.
The PC and Android launchers are the same file (`pc_launcher.cpp`); none of the lines below is inside an
`__ANDROID__` guard.

| Place | Black 2 / Platinum | Explorers of Sky (`C2SE`) | Missing |
|---|---|---|---|
| Game list entry (`KnownGames`, launcher.h) | `IREO` "Pokemon Black 2", `black2.sav`; `CPUE` "Pokemon Platinum" | `C2SE` "Pokemon Mystery Dungeon: Explorers of Sky", `pmd-explorers-of-sky.sav` | none |
| Reading the ROM (`ReadGame`) | known by its game code | the same, and `Game::generic` set (`IsGenericGame`, gamecode.h) | none |
| Playable (`Playable`, pc_launcher.cpp) | needs `data/funcs/<code>.txt` | plays without a table (`g.generic`); with one, the table only names the game's modes | none |
| Function table, made at build time | Black 2: `tools/bw2/funcmap.py` from pokebw2's symbols (`fetch_symbols`, pinned commit), `-` for the ROM; Platinum: `cp tools/platinum/CPUE.txt` (kept in the repository) | `cp tools/pmd/C2SE.txt` in both the PC and the Android scripts, as Platinum's: made by `tools/pmd/funcmap.py` from pmdsky-debug `80f28e0`, kept in the repository, so a build needs no network. Addresses and names only: an overlay function's first bytes are `?` (read from the player's ROM), the main program's `-` | none |
| Table passed to the game (`Start`) | `--funcs data/funcs/<code>.txt` | the same where the table exists (it does in every package) | none |
| Tables copied out of the APK (`ExtractFuncs`, Android only) | in the code list | in the code list | none |
| Package content check (`check_contents`; the APK's) | in the allow-list | in both allow-lists | none |
| Opening a ROM directly (`--rom`, `DirectRom::Ds`) | any known game | the same (`tests/test_direct_rom.cpp` has a `C2SE` case) | none |
| Saves | `<saves>/black2.sav`, 512 KB | `<saves>/pmd-explorers-of-sky.sav`, 128 KB (`DsSaveBytes`, used by the saves page's size and health checks) | none |
| Save states | the emulator's slots, the same for every DS game | the same | none |
| Hub and Mover (Pokemon saves) | listed | left out (`g.generic`, `HubGames`) | the companion pages and Nuzlocke tracker: to check (task 2.5) |
| Credits | pokebw2, aletheia, pokeplatinum | pmdsky-debug added (launcher's Credits page, `NOTICE`) | none |
| `tools/pc/README.txt` ("It plays your own copies of:") | listed | not listed | a line (task 2.2) |
| `README.md` Supported games | listed with platforms | "Android; Windows and Linux to come" | the platforms once tested (task 2.6) |

**Screen size (phase 2, section 3: the developer's output, nothing invented).** Searched `pmd.h`,
`pmdground.h`, `pmdwide.h`, `wide2d.h`, `widefill.h`, `generic_scene.h` and the branch's lines in `main.cpp`,
`merged.h`, `layout.h` and `gpucompose.h` for fixed sizes, margin widths and aspects. None found: the only
pixel numbers are the DS screen's own (256 x 192). The merged view's width comes from the developer's output
size and `g_mergedAspect` (`viewWidth`); the margins are `(viewWidth - 256) / 2`; the dungeon's drawn-out
columns are `min(12 * 8, (viewWidth - 256) / 2)` (12 columns are what the game's map holds beside the
screen, enough for 20:9); the panel's size is a fraction of the DS screen (SECOND SCREEN SIZE). "20:9" and
"16:9" appear only in comments. Nothing changed.
