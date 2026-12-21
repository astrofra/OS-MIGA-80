# Drawing with PIXEL, PLANAR and OBJECTS

MIGA-80 uses two AGA playfields and an ordered sprite list. The reference
floppy includes `layers.lua` for the two bitmap layers and `orbys.lua` for
a moving grid of 64 masked sprites.

```lua
function main(): void
  layer(PLANAR)
  line(0, 0, 255, 255, 3)
  pset(32, 40, 7)
  layer(PIXEL)
  line(0, 255, 255, 0, 12)
  pset(32, 40, 0)
end
```

Each run starts on `PIXEL`, preserving existing `pset` programs. `layer` accepts
`PLANAR`, `PIXEL` or `OBJECTS`. Coordinates are signed `i32` and colors are canonical
`u8`, with values above 15 ignored. A pixel outside 0..255 is ignored. Lines
include both endpoints, are canonicalized top-to-bottom (left-to-right for
horizontal lines), then clipped to the 256 x 256 surface. Integer intersections
truncate toward zero. Reversing endpoints therefore gives the same pixels.
Clipping uses bounded Cohen-Sutherland iterations and 64-bit intermediate
arithmetic, including for extreme signed coordinates.

| Layer | Storage and primitive | AGA destination |
|---|---|---|
| OBJECTS | Up to 128 visible sprites submitted in order | Masked blits over PF1, last sprite on top |
| PIXEL | 65,536 byte pixels, assembly `pset`, CPU Bresenham `line` | PF1/front, bitmap planes 0/2/4/6 after four-plane C2P |
| PLANAR | Four 8,192-byte Chip-RAM bitplanes; CPU bit writes for `pset`, direct blitter line mode for `line` | PF2/back, bitmap planes 1/3/5/7 |

PIXEL color zero reveals PLANAR. PLANAR zero selects the base/backdrop color.
Both drawing paths replace existing color bits, including clearing bits when
writing a lower color or zero. The completion status occupies the bottom eight
PIXEL rows. An animated program publishes with `flip()`. A static program
can end after drawing and the editor displays the result.

## Sprite sheet and object list

This example prepares a tile once, leaves the diagonal on PLANAR and draws
two moving copies at different positions. The second copy is mirrored and
recolored. The first copy retains its own palette mapping.

```lua
function main(): void
  local x:i32=0
  local i:i32=0
  local t:fix=0.0
  layer(PLANAR)
  line(0,0,255,255,5)
  while i<8 do
    sset(i,i,9)
    sset(0,i,7)
    i=i+1
  end
  layer(OBJECTS)
  while t<5.0 do
    x=120+i32(80.0*sin(t*3.0))
    pal(9,9)
    spr(0,x,120)
    pal(9,12)
    spr(0,248-x,120,1,1,true,false)
    flip()
    t=time()
  end
end
```

| Lua | Meaning |
|---|---|
| `sset(x,y,c)` | Write one ink in the run's initially blank 128 × 128 sheet. Out-of-bounds writes and inks above 15 are ignored. |
| `sget(x,y)` | Read a raw `u8` ink, or zero outside the sheet. |
| `spr(n,x,y[,w,h,flip_x,flip_y])` | Queue an image at the signed top-left position. Optional trailing arguments default to `1,1,false,false`. |
| `pal(a,b)` | Map source ink `a` to PF1 ink `b` for subsequent sprites. `pal(a,a)` restores that entry. |
| `palt(a,t)` | Skip source ink `a` when `t` is true. Initially only 0 is skipped. |
| `layer(OBJECTS)` | Select the list so `cls(0)` discards pending sprites. Use PIXEL or PLANAR for `pset`, `line`, `tri` and `print`. |

Sheet and screen coordinates are `i32`. Tile indices, sizes and inks are
`u8`, and the mirror and transparency flags are `bool`. Number the sheet's
8 × 8 cells left to right, then top to bottom, from 0 to 255. Width and
height count adjacent cells. For example, `spr(17,10,20,2,2)` copies a
16 × 16 square starting at sheet pixel (8,8). Mirrors apply to the entire
rectangle. Empty rectangles and rectangles crossing a sheet edge are ignored.
The destination is clipped on all four sides before accessing a plane.

`spr` always queues on OBJECTS. Each call saves its palette and transparency
settings. The sheet itself is sampled at presentation, so finish editing it
before `flip()`. A skipped pixel leaves the destination intact. An opaque
pixel mapped to PF1 ink zero reveals PLANAR, even over an earlier sprite.
All other mappings start as identity. The first 128 on-screen requests are
accepted per frame. Further requests are ignored. Each `flip()` consumes the
list, even when it is empty. No manual sprite erasure is required.

### Rendering and memory

Only programs using the sprite services allocate the 16 KiB sheet and
the bounded list. Animated programs using these services also reserve a
Chip RAM cache with 11,520 bytes for mask and image words, plus keys and
offsets. Each variant is keyed by source rectangle, alignment modulo 16,
mirrors and remapping. Changing a sheet pixel invalidates the cache.
The first use generates each shifted variant. One 16 × 16 tile at all 16
alignments takes 4,960 bytes including its masks. The aligned case needs
only one word per row. A full cache ends the current batch before its words
can be reused, so even a 128 × 128 image at shift 15 fits.

The blitter uses A for the mask, B for one source plane and C/D for the
existing PF1 plane, with minterm `$CA`. The owner prepares batches outside
the critical section and waits for DMA before reusing storage. Each of the
two animation buffers tracks its previous object bounds in 16-pixel words.
When PIXEL is empty, the owner clears those bounds to zero before the next
batch. A nonempty PIXEL image is restored by C2P when stale or covered by
old objects. A PIXEL clear to zero invalidates both buffers and lets the
blitter clear them on their next use. Unchanged PLANAR artwork persists.

## PLANAR triangle batches

A queue containing `cls(0)` followed by two to six `tri()` calls can draw PF2
in four descending blitter fills. The CPU resolves each scanline in submission
order while the blitter clears the four planes. A later triangle replaces
earlier ink, including with color zero. Adjacent spans of equal color merge.
The [native code](../src/graphics/planar_fill.c) stores up to twelve transitions
per line in the existing 8 KiB triangle mask. After the last clear, it writes
the XOR of the two neighboring colors one pixel left of each transition.
The right boundary can be 256. At x = 0 the carry runs off the left edge.

The owner compares the union rectangle at eight 16-bit transfers per word
with the sum of the individual mask rectangles at fifteen transfers per
word. A tie, a larger union cost or fewer than two covered triangles sends
the draws through the ordered mask path after the clear. Nonzero backgrounds,
partial writes, mixed queues and larger batches keep the existing mask path.
There is no change to the Lua calls or their order.

## PLANAR meshes

Select `layer(PLANAR)`, set the view and pose, then call `draw3(id, FLAT)`
or `draw3(id, WIRE)`. See the [complete call table](MIGA-80-planar-3d-roadmap.md#lua-contract)
and [cornell.lua](../assets/demo/cornell.lua). A zero clear followed by
consecutive flat meshes allows one resolved batch. Each additional mesh
reserves room before touching previous colors. If capacity runs out, the
previous batch goes first and ordinary ordered triangles carry the rest.
A line, pixel, nonzero clear or partial redraw preserves the same ordering.

`flip3()` permits the supervised worker to start the next frame once the
display request is accepted. It can write its private geometry and rows.
The owner waits for both safe and displayed replies before reusing a
bitmap. The first presentation starts the clock synchronously. A normal
`flip()` or direct execution keeps the original blocking behavior.

## PLANAR persistence across flips

The two animation bitmaps start with identical, cleared PF2 planes. After
both display and safe-buffer replies, the drawing owner marks the newly
hidden PF2 stale if the published image changed. The next operation decides
whether it needs the displayed image.

| First operation on a stale PF2 | Owner action |
| --- | --- |
| PLANAR `cls(color)` | Write all four planes directly, including for nonzero colors. |
| PLANAR pixel, line, triangle or visible text | Copy the displayed PF2 once before the first partial write. |
| `flip()` with no PLANAR changes | Copy once before requesting the swap, even for an empty frame or a PF1-only change. |

After a copy with no new drawing, both bitmaps are current. Subsequent
PF1-only flips leave PF2 alone. A full redraw saves a 32 KiB read and a
32 KiB write. No Lua calls or extra buffers are required.

In the animation report, `pf2_copies` counts front-to-back synchronizations
and `pf2_discards` counts pending copies superseded by a full clear.
The first clear starts from two equal bitmaps. Returning to the editor
retains the last displayed image separately from these counters.

## Hosted AGA palette

Both playfields start with the Workbench Sunset palette. PF1 selects
registers 0–15 and PF2 selects 16–31. `color_response(RESPONSE_CORNELL)`
and `color_response(RESPONSE_STUDIO)` replace both banks with the room
and lamp palettes respectively. The host restores the editor colors on exit. The hosted screen adds a four-instruction user Copper list
at viewport line zero: WAIT, BPLCON3=`1040`, BPLCON4=`0011`, END. This sets
PF2OF=4 (offset 16) and BPLAM=0 (no palette XOR), after the system's palette
loads. Intuition merges the list and releases it on CloseScreen, following the
[RKM user Copper list contract](https://www.theflatnet.de/pub/cbm/amiga/AmigaDevDocs/lib_27.html).

This corrects the Kickstart 3.0 / FS-UAE configuration which reported the
requested ColorMap bases but emitted BPLCON3=`1c40` and BPLCON4=`1011`.
The bitmap geometry and ColorMap roundtrip were correct while visible PF2
colors came from the wrong bank. The corrected blue/orange line fixture was
also inspected visually in FS-UAE; physical A1200 confirmation remains open.

## Direct hardware and supervision

PLANAR commands enter an owner-allocated queue of at most 16 entries. Pixels
share the queue with lines, so an erase or overwrite cannot overtake a pending
DMA operation. Full batches wake the supervising task. A partial final batch
is flushed after successful native completion and discarded on stop/fault.

The owner calls `OwnBlitter` and `WaitBlit` once at batch entry, then `Forbid`.
All line setup and completion polling use `$DFF000` directly. There are no
`Draw`, `Move`, `SetAPen`, or other graphics-library drawing calls in that path.
The owner uses blitter line mode with the A error accumulator, a constant B
texture, C/D pointers to each plane, and minterm `$CA` to replace the selected
bits. `BLTSIZE` starts each plane operation last. The algorithm follows the
[Commodore Hardware Reference Manual, blitter line mode](https://www.theflatnet.de/pub/cbm/amiga/AmigaDevDocs/hard_6.html#6-8).

PLANAR commands, OBJECTS and PF1 erasure share the same ownership code.
The owner enables blitter DMA and `BLITHOG` for the batch. The latter gives
the blitter priority over the CPU in otherwise available Chip RAM slots.
Every DMA write finishes before the owner restores the bits it changed,
calls `DisownBlitter` and ends the scheduling lock with `Permit`. A clipped
line touches at most 256 pixels per plane. A full-plane clear writes 8,192
bytes using channel D alone. Each batch holds at most 16 commands.

`Forbid` suspends task switching during a batch. Interrupts stay live for
the CIA-B music timer, keyboard and display. The owner and worker use Exec
signals and the display buffer messages from graphics.library between
batches. Masking interrupts throughout a program would block these services.

The animation report records the active merged Copper list's `FMODE` and
display fetch window at the first confirmed flip. With both low bits set,
AGA fetches eight bytes per bitplane access. The blitter still operates on
16-bit words. See the [Commodore AA specification, page 24](https://shanson.com/spencer/Amiga-AA-Chipset.pdf#page=24)
and the [Hardware Reference Manual on blitter DMA](https://www.theflatnet.de/pub/cbm/amiga/AmigaDevDocs/hard_6.html).
At batch entry the owner samples `DMACONR` and `INTENAR`. The report's
`always` fields intersect the samples and `seen` combines them by OR.
These masks describe enabled channels and interrupts. They cannot count
transfers or interrupt calls. See the [Orbys measurements](MIGA-80-orbys.md).

Before any compiled program starts, including a single-frame program,
MIGA-80 hides the pointer and removes mouse buttons and motion from its
window's IDCMP subscription. Raw keys remain enabled for ESC. On a sole
active MIGA-80 screen with no additional reserved hardware sprites, the
owner also pauses sprite DMA. After the worker exits, stops or faults,
the owner restores the window subscription and pointer and re-enables
sprite DMA only if it suspended it. Other applications retain their
AmigaOS input handling.

The generated worker holds no blitter ownership, allocation, pending I/O, or
hardware register access. ESC can remove it during computation or while it
waits for the owner. If input arrives during a batch, the supervisor handles
it after that bounded batch returns. Queue buffers and signals are released
only after the worker has gone. Ctrl-Q still exits source/result/error; ESC
stops or returns to source. No physical latency/performance figure is claimed.

## Compiler contract and verification

`line(i32,i32,i32,i32,u8)` evaluates all five arguments in source order. Typed
IR retains one line call; value IR lowers it to two ordered effects:
`line_start(x0,y0,color)` and `line_end(x1,y1)`. Both obey the existing maximum
three-register native call ABI. Values needed after either call survive
`D0-D2/A0-A1` clobbers. The optional drawing context is 164 bytes, retaining all
36 guarded-profile bytes at their existing offsets. See the
[native ABI](MIGA-Lua-native-ABI-v0.md) for the added service entries.

The guarded stack bound adds 1,024 bytes for the trusted C drawing path when a
program contains a live non-pset runtime call. Mandelbrot keeps its 96-byte bound,
464-byte guarded code image, and `c4604fc7` pixel checksum.

```sh
gmake drawing-test
gmake check
gmake miga80-demo-adf-fs-uae-graphics
gmake miga80-demo-adf-fs-uae-stop
gmake miga80-demo-adf-fs-uae-workflow
gmake orbys-fs-uae
```

The direct-execution comparison uses the same expected graphics report:

```sh
MIGA80_FS_UAE_TIMEOUT_SECONDS=260 scripts/test-miga80-demo-adf-fs-uae.sh \
  build/distribution/miga80-source-view.adf \
  tests/smoke/source-view-adf/graphics-expected.txt GRAPHICSTEST_DIRECT
```

The sanitized host suite checks all octants/ties against an independent
nearest-pixel oracle, 20,000 extreme clipping inputs, pixel replacement,
argument rejection, and malformed IR. Musashi executes O0, O1, and guarded O1
from both native and GNU emission with deliberately clobbered caller registers.
O1 encodings are also byte-identical; O0's textual emitter omits fallthrough
jumps that the direct baseline retains, so their comparison is semantic.

The AGA `GRAPHICSTEST` first runs [the sprite fixture](../tests/runtime/sprites.lua)
through F5. A nonzero PLANAR clear precedes a zero clear with four clipped,
overlapping triangles, including a color-zero cutout. The test requires one
4,096-word XOR rectangle. A pixel, a masked triangle, a line and a glyph
then modify successive stale buffers.
The next six frames exercise mixed PIXEL content, an empty frame, reused
back buffers, clipping, palette changes, overlap and mirroring. The owner
must observe five PF2 copies and one superseded copy. The
final screen covers the full coordinate range so stale objects anywhere in
PF1 would change the reference checksum. The next two runs replay cube
[pose 29](../tests/runtime/cube-29.lua) and [pose 173](../tests/runtime/cube-173.lua)
with one XOR batch each and compare the readback with the host renderer.
The final three runs repeat the line and triangle fixture through F5, compare
PIXEL checksum `18d74cc6` and PLANAR checksum `022d41fe` with the host oracle,
check 19 accepted hardware lines per run, and read all 65,536 pixels from the
eight-plane destination each time. The test checks source return, Ctrl-Q, signal
release, warmed free memory, and hosted cleanup. On source, result, and source
return, it also inspects the installed non-interlaced Copper list, bounded by
its own allocation while task switching is suspended: eight-plane dual mode,
PF1 priority, PF2 offset, palette XOR, and both RGB nibbles of all 32 colors.
These checks are specific to the current exclusive screen without raster
effects; a future scanline palette needs checks at each visible interval.
`STOPTEST` injects a mouse click through input.device before F5 and ESC.
It checks that no mouse messages reach the supervisor, that ESC still stops
the program and that the window's original input mask is restored. The
unguarded PLANAR loop must execute hardware lines before it stops.
`SELFTEST` checks the same restoration after normal completion, budget
exhaustion and a forced division fault. The Orbys test checks the AGA fetch
mode and the DMA and interrupt masks alongside playback and sprite counts.

Reports: `build/reports/drawing-host.txt`,
`build/reports/source-view-adf-graphics-fs-uae.txt`, and
`build/reports/source-view-adf-stop-fs-uae.txt`.

The animation extension adds `cls`, `flip`, `time`, `sin` and `cos`, with two
complete AGA buffers. See [the Lua cube](MIGA-80-cube-animation.md) for publication
and buffer-content semantics.

Filled triangles, their bounded coordinate domain and exact shared-edge rule
are documented with the [solid cube samples](MIGA-80-solid-cube.md). The graphics
regression now also covers clipping, degenerate triangles, one-pixel spans and
color-zero erasure on the real blitter and chunky ASM paths.
