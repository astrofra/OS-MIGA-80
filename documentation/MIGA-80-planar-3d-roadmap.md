# Planar 3D on a stock Amiga 1200

**Engineering roadmap · 2026-12-21 · baseline 0.4.1 (`f09ce25`) · updated for 0.5.0**

Build one indexed, flat-lit cube that reaches **25 distinct frames per second**
with the MOD playing on a PAL 68EC020, 2 MiB of Chip RAM and no Fast RAM.
Keep the Lua call small. Let the native renderer see a complete mesh, the
target buffer and the next display deadline together. Start with the existing
four-plane `PLANAR` layer. Keep `PIXEL` and `OBJECTS` available for overlays.

**0.4.3 implements the direct fill experiment from step 4** on top of
[deferred PF2 preservation](MIGA-80-drawing-primitives.md#planar-persistence-across-flips)
from 0.4.2. The existing Lua cube now uses four descending fills per frame.
The [indexed mesh API](#lua-contract) now runs on the target. The first
[artwork](../assets/demo/cornell.lua) uses both playfields. See the
[paired measurements](#cornell-box-first-pass) for the current gap to 25 fps.

## Step 1 results

The same Lua programs ran on 0.4.1 and 0.4.2 under FS-UAE 3.2.35, PAL
A1200, Kickstart 3.0, 2 MiB Chip RAM and no Fast RAM. Both versions use the
same blitter clear. Each rate divides the reported frame count by elapsed
time. These are individual emulator runs. Hardware timing remains open.

| Scene | 0.4.1 frames/s | 0.4.2 frames/s | PF2 copies in 0.4.2 | Copies superseded by clear |
| --- | ---: | ---: | ---: | ---: |
| Wire cube | 12.56 | 16.73 | 0 | 167 |
| Lit cube with MOD | 8.19 | 9.04 | 0 | 90 |
| 52 line segments with MOD | 8.32 | 9.15 | 0 | 109 |
| Orbys with MOD | 7.86 | 8.12 | 2 | 164 |

The wire cube went from 126 frames in 10.031 seconds to 168 in 10.039 seconds,
roughly one presentation every three PAL refreshes instead of four.
The lit cube reached 91 frames in 10.061 seconds. Each clear after the
first saved 64 KiB of traffic. This removes one source of wasted bandwidth
and leaves the mask work as a priority for the 25 Hz goal. The two Orbys
copies preserve the mountain backdrop and the subsequent black background.
The [mixed graphics regression](MIGA-80-drawing-primitives.md#planar-persistence-across-flips)
also verifies partial draws and empty frames with and without supervision.

```sh
gmake solid-cube-fs-uae
gmake miga80-cube-fs-uae
gmake orbys-lines-fs-uae
gmake orbys-fs-uae
gmake miga80-demo-adf-fs-uae-graphics
```

## What a 256 × 256 frame cost in 0.4.1

One plane is 32 bytes × 256 rows = 8 KiB. PF2 occupies 32 KiB. The current
[animation buffers](../src/demo/animation.c) each contain **eight** planes.
PF1 holds PIXEL and the masked objects, PF2 holds PLANAR. Even a transparent
PF1 participates in display DMA. The PLANAR cube already performs zero
chunky-to-planar conversions during animation. Keep that invariant for 3D.

| Traffic | Amount | When it occurs |
| --- | ---: | --- |
| Visible display payload, 4 + 4 planes | 64 KiB | Every PAL refresh, including repeats |
| Front-to-back PF2 preservation | 32 KiB read + 32 KiB written | After a flip that changed PF2 |
| Four destination-only PF2 clears | 32 KiB written | Every `cls(0)` in the cube loop |
| Triangle masks and color writes | 146.42 KiB on average | Per pose in the 250-frame host trace |

At 25 Hz the display consumes two refreshes per rendered frame. That brings
the above payload to **370.42 KiB per frame** before CPU instruction fetches,
geometry, span scratch, mask seeds, music, Copper, refresh and arbitration.
These byte counts describe different kinds of access. Dividing their sum by
a single RAM bandwidth would give a misleading frame time.

[The 0.4.1 drawing owner](https://github.com/astrofra/OS-MIGA-80/blob/f09ce25/src/demo/drawing_host.c)
waited for display and safe-buffer notifications, then called
`preserve_planar_frame()`. The [solid cube](../assets/demo/cube-solid.lua)
immediately cleared that copy.
The worker also waits when the 16-command queue fills or `flip()` is pending.
For each nonempty triangle the owner computes row spans, clears a scratch
rectangle, seeds its edges, fills the mask, then updates all four planes.
The CPU and blitter spend much of this sequence waiting for one another.

### A lower bound from the actual cube

Run the existing geometry test, then replay its projected triangles against
the canonical images with the [host analysis](../scripts/analyze-planar-cube.py).

```sh
gmake solid-cube-test
python3 scripts/analyze-planar-cube.py
```

The trace samples ten seconds at a fixed 25 Hz. Its 589 faces produce 1,178
triangles, of which 1,177 have coverage. Count each rectangle in 16-pixel
words × rows, including the seed immediately left of a span where possible.

| Candidate | Rectangle words across 250 poses | 16-bit transfers per word | Mean blitter payload per pose |
| --- | ---: | ---: | ---: |
| Ordered triangle masks (0.4.1 and 0.4.2) | 1,249,425 | 15 | 146.42 KiB |
| One mask covering each pair of face triangles | 856,676 | 15 | 100.39 KiB |
| One bounding rectangle for four direct plane fills (0.4.3) | 694,056 | 8 | 43.38 KiB |

The mask path spends one transfer on mask clear (D), two on fill (A→D)
and twelve on four composites (A, C, D). Grouping pairs would reduce this
payload by 31.4% if their coverage can be represented exactly. The last row
counts four A→D fills. All rows exclude the PF2 clear, CPU seed writes and
the work needed to find visible spans. The two implemented paths differ
by **70.4% of face DMA payload** on this trace. Including the same 32 KiB PF2
clear in both totals gives 178.42 and 75.38 KiB per pose.

The [Commodore blitter timing model](https://www.theflatnet.de/pub/cbm/amiga/AmigaDevDocs/hard_6.html)
gives an optimistic floor. At 7.09 MHz a D-only full PF2 clear takes at least
`16,384 × 4 / 7.09 MHz ≈ 9.24 ms`. The mask passes cost at least
`4,997.7 × (4 + 4 + 4 × 6) / 7.09 MHz ≈ 22.56 ms` on average. Together that is
**31.8 ms of a 40 ms frame** before setup, extra fill cycles, contention and
the copy. Some CPU work can overlap this interval. A 20 ms target already
requires a different mix of operations.

### What happened when we changed the clear

The following are exploratory runs of `cube-solid.lua` under FS-UAE 3.2.35,
accuracy 1, PAL A1200, Kickstart 3.0, 2 MiB Chip RAM, no Fast RAM, with the
four-channel MOD. The first run used `gmake solid-cube-fs-uae`. Temporary
builds then bypassed PF2 preservation **only for this full-redraw workload**.
All used the existing hosted display, ownership and `BLITHOG` policy. None
of these unconditional shortcuts shipped. The production implementation
retains the blitter clear and decides which frames need preservation at runtime.

| PF2 policy | Clear of four 8 KiB planes | Frames / elapsed | Mean clear alone |
| --- | --- | ---: | ---: |
| 0.4.1 preservation | Blitter D only | 82 / 10.014 s | — |
| Skip copy | Blitter D only | 92 / 10.061 s | 11.543 ms |
| Skip copy | Eight `MOVE.L D0,(A0)+` | 94 / 10.062 s | 6.101 ms |
| Skip copy | Eight `MOVE.L D0,-(A0)` | 94 / 10.062 s | 6.069 ms |
| Skip copy | One `MOVEM.L D0-D6/A1,-(A0)` | 94 / 10.061 s | 6.090 ms |
| Skip copy | Blitter on planes 0 and 2, CPU on 1 and 3 within PF2 | 94 / 10.061 s | 5.789 ms |

The third column is the final replay of each hosted test. Its clock starts
at the first confirmed display. It samples poses by elapsed time, so the
sequences differ from the fixed trace. The last column comes from a separate
diagnostic that rotated all five kernels through the same hidden bitmap.
Each kernel cleared a nonzero test pattern correctly, then ran 193 timed
clears. `ReadEClock` measured setup through completion at 709,379 Hz. CPU
loops write 32 bytes per iteration, 256 iterations per plane. The split
variant launches one D-only blit, clears the next plane with forward stores,
waits, then repeats for the second pair.

The three CPU means span 0.032 ms. Keep the simple forward loop as the
control. [Motorola's MOVEM description](https://www.nxp.com/docs/en/reference-manual/M68000PRM.pdf#page=232)
allows predecrement through an ordinary address register. A0 can start just
past the plane. Leave A7 available for the [Exec task stack](https://wiki.amigaos.net/wiki/Exec_Tasks).
The split clear occupies both processors. A longer blitter-only clear could
still finish a frame earlier if the CPU transforms the mesh during that time.
Measure that overlap on hardware before selecting a default.

### Direct PLANAR fill in 0.4.3

For each scanline, intersect the projected faces at pixel centers. Preserve
the existing half-open span convention. Resolve overlap in submission order
and emit a transition whenever the visible palette index changes. At boundary
`x`, write the bits of `left_color XOR right_color` at `x - 1`. Omit the
off-screen seed at zero. Include the transition back to background at the
right edge. Start with a zeroed region, then run one descending exclusive
fill per PF2 plane, with carry reset to zero on every row.

For a row containing colors `0 0 3 3 5 5 0 0`, the seed values are
`0 3 0 6 0 5 0 0`. A right-to-left cumulative XOR reconstructs the row.
The blitter can perform that operation independently on each bitplane.

Blindly XORing every triangle edge fails on **39 pixels in frame 29 and
4 in frame 173**. The projected triangles overlap after rounding. Resolving
the spans first matches all 16,384,000 reference pixels on the host.
`gmake solid-cube-test` runs the [production C code](../src/graphics/planar_fill.c)
and simulates the final four fills. It compares all four planes with the ordered
renderer and checks the rectangle totals. `GRAPHICSTEST` runs those two poses
through the native compiler and AGA blitter. A separate mixed fixture also
checks clipping at both screen edges, color-zero overdraw and PF1 preservation.

The [owner](../src/demo/drawing_host.c) recognizes a zero clear followed
by two to six triangles in one PLANAR queue. It starts successive plane clears
while the CPU prepares spans in the old 8 KiB mask. Each scanline stores
up to twelve ordered changes of ink. Painting a span preserves the outside
colors, removes any interior boundaries and adds at most two new boundaries.
This also removes the shared diagonal between same-color triangles.
The CPU waits for the last clear before writing seeds. The blitter then reads
and writes the same word-aligned rectangle in each plane. The owner drains
the last write before publication. [Mask fallback rules](MIGA-80-drawing-primitives.md#planar-triangle-batches)
preserve mixed and persistent artwork and avoid expensive unions on sparse scenes.

### Timed cube with music

The original [Lua program](../assets/demo/cube-solid.lua) ran under FS-UAE
3.2.35 at accuracy 1, PAL A1200, Kickstart 3.0, 2 MiB Chip RAM, no Fast RAM.
Each row uses the final replay of the SOLIDTEST harness. The control
reruns the packaged 0.4.2 ADF. The three unversioned rows are development builds.
Two separate boots of the 0.4.3 ADF with `gmake solid-cube-fs-uae` produced
identical final reports.

| Renderer | Frames | Elapsed (s) | Frames/s |
| --- | ---: | ---: | ---: |
| 0.4.2, individual masks | 91 | 10.041 | 9.06 |
| Sort span endpoints and resolve the last writer | 100 | 10.081 | 9.92 |
| Write left and right edges directly over the visible height | 111 | 10.061 | 11.03 |
| Merge visible runs during submission | 114 | 10.041 | 11.35 |
| 0.4.3, shortcut empty rows and same-ink extensions | 121 | 10.021 | 12.07 |
| 0.4.4, same renderer with O1 division shifts, two runs | 123 | 10.041 | 12.25 |

The [O1 compiler change](MIGA-Lua-optimization-strategy.md#power-of-two-division-on-the-solid-cube)
saved roughly 4,327 model cycles per pose on the fixed trace. The complete
demo gained about 1.5% in FS-UAE compared with 0.4.3. The final run still
spent 46.17 ms per frame on the hidden bitmap.

The 0.4.3 run gained **33.2% in frame rate** over 0.4.2. After 504 ticks, `music_position()`
returned 84 (order 1, row 20) and all four Paula channels had been active.
All 121 frames used the direct fill path, with zero masked draws, PF2
copies or C2P conversions. The clock
starts on the first confirmed presentation. Lua samples the animation by
elapsed time, so this run visits different poses from the fixed 25 Hz trace.

The 0.4.3 target report in `build/reports/SOLIDTEST-fs-uae.txt` counts 326,430
union rectangle words and 588,115 individual rectangle words for the same
121 poses. Multiplying by 16 and 30 bytes respectively gives **42.15 vs
142.40 KiB per frame**. These figures model blitter transfers from the actual
rectangles. The 32 KiB PF2 clear, CPU seed writes and display fetches are
separate. Only the direct fills ran on these poses.

| Timed work on the hidden bitmap | E-clock ticks at 709,379 Hz | Mean ms/frame |
| --- | ---: | ---: |
| Four clears, CPU span preparation and wait for the last clear | 2,363,760 | 27.54 |
| Write color transitions to PF2 | 626,795 | 7.30 |
| Set up and complete all four fills | 977,907 | 11.39 |
| Total | 3,968,462 | 46.23 |

The intervals include contention, interrupts and clock-reading overhead.
The first interval overlaps CPU and DMA work. Lua geometry, queue submission,
blitter acquisition and presentation fall outside this breakdown. The raster
work alone still exceeds the 40 ms target. Profile the span loop and clear
schedule together before moving transforms into the native mesh renderer.
Physical A1200 timing remains open.

## Lua contract

An indexed mesh is an immutable resource. Lua controls the instance, light
and camera. The renderer owns the vertex and index buffers, scratch storage
and hardware schedule. A cartridge can draw the same mesh at several poses.

```lua
function main(): void
  local cube:u8 = mesh("cube")
  local t:fix = 0.0
  music_play("SYS:mods/93_10_12_A_SYNTH_1.mod")
  layer(PLANAR)
  view3(410.0, 1.0, 32.0)
  light3(-0.2, 0.2, -0.7)
  while t < 10.0 do
    cls(0)
    pos3(0.0, 0.0, 6.0)
    rot3(t*0.55+0.65, t*0.8, 0.0)
    draw3(cube, FLAT)
    flip3()
    t = time()
  end
end
```

| Call | Behavior |
| --- | --- |
| `mesh("cube")` | Resolve a built-in literal name at compile time to a `u8` handle. Unknown names fail compilation. Invalid handles and modes draw nothing. |
| `view3(focal, near, far)` | Use a centered perspective camera looking along +Z. Focal length is in pixels. Focal range 1 to 1024, near at least 1/64, far beyond near. Invalid input preserves the previous view. |
| `pos3(x,y,z)`, `rot3(rx,ry,rz)` | Replace translation and angles in radians. Rotate Y, then X, then Z, then translate. |
| `light3(x,y,z)` | Set a camera-space vector toward the light. Its magnitude encodes intensity. |
| `draw3(id, FLAT)` or `draw3(id, WIRE)` | Snapshot the current state and enqueue one ordered PLANAR draw. WIRE uses unique mesh edges without face diagonals. |
| `cls(color)`, `flip()` | Keep their existing layer and publication semantics. A mesh never clears or presents implicitly. |
| `flip3()` | Present both playfields. After the first confirmed frame the supervised worker can prepare the next frame before Intuition acknowledges the swap. Direct execution stays synchronous. |

| `mesh()` name | ID | Shared vertices | Use |
| --- | ---: | ---: | --- |
| `"cube"` | 1 | 8 | Six face normals and the lighting ramp |
| `"cornell"` | 2 | 44 | Open room, emitter, blocks, shadows and wall accents |
| `"desk"` | 3 | 16 | Stage and lamp base |
| `"pool"` | 4 | 16 | Patch of light and a contact shadow |
| `"link"` | 5 | 14 | Pivot and arm, instanced twice |
| `"lamp"` | 6 | 22 | Rectangular LED head |

The initial library lives in [mesh3.c](../src/graphics/mesh3.c). It uses
signed 16-bit coordinates in units of 1/128, four byte-sized indices per
quad, a constant ink or a signed normal axis, and explicit pairs of vertex
indices for wire edges. The cube has eight shared vertices and twelve edges.
Lua supplies Q16.16 values. The native kernel uses ten fractional bits for
positions (translation limited to ±64), fourteen for rotation and lighting,
and four for focal length. The light components clamp to ±1. The default
view is (410, 1, 32) with the object at (0, 0, 6).

A material selects a constant ink or an ordered ramp of PF2 indices plus
an ambient term. For the cube, use indices 2 through 9 and ambient 0.2.
Clamp `ambient + dot(normal, light)`
to [0,1], then choose `clamp(ceil(8 × intensity) - 1, 0, 7)` in the ramp.
This preserves the sample's strict threshold comparisons. Shade once per
face. The existing color response maps the resulting index to display RGB.

Each draw transforms shared vertices once. The renderer clips convex
faces and wire edges to the depth interval, projects new intersections,
rejects reversed triangles, and clips raster work at the viewport. The
Cornell geometry uses explicit painter order for a small camera orbit.
There is no depth buffer or general hidden-surface solver. A zero PLANAR
clear permits the worker to resolve rows in private memory. Other backgrounds
use ordered primitives. Lua never receives a bitmap pointer.

Future cartridge meshes need an importer that checks indices, winding,
maximum clipped output and material ranges. Measure its memory limits and
the cost of native calls against the execution budget before exposing that
path. The current [three-register ABI](MIGA-Lua-native-ABI-v0.md) appends
six service addresses at offsets 140 through 160 in the drawing context.

## Cornell Box first pass

The [current Cornell reference](https://bowers.cornell.edu/computer-graphics)
uses a red left wall, green right wall, ceiling light and two blocks.
The overlay credits the authors of the [1984 radiosity paper](https://dl.acm.org/doi/10.1145/964965.808601).
[Cornell's history](https://bowers.cornell.edu/cornell-box) distinguishes
the empty 1984 room from later experiments with occluding objects.
The study uses flat inks for the walls, light, blocks and floor shadows.
The camera orbit is the inverse of rotating the room around its centre
before translating it down the view axis. Static PIXEL text needs a single
conversion on each of the two animation buffers.

The original 20-second experiment at `e581fef` uses the same scene, MOD and PAL A1200
settings in all four runs. Only the flip call and Fast RAM setting change.
Each result is a single FS-UAE run at accuracy 1.

| Memory | Blocking frames | Blocking fps | Early frames | Early fps | Preparations started before both replies |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2 MiB Chip | 66 | 3.25 | 72 | 3.57 | 70 |
| 2 MiB Chip + 4 MiB Fast | 92 | 4.58 | 105 | 5.21 | 103 |

Every frame transformed 44 vertices, used one resolved batch, and caused
zero PF2 preservation copies. All four runs converted PIXEL twice per program.
The first flip starts the clock, the last submission is drained on exit.
This measures overlap with display acknowledgement. All blits are complete
before the swap request. Timings on a physical machine remain open.

## Two-scene demo

[Run the Lua source](../assets/demo/cornell.lua) or view the
[silent animation](cornell-box.gif). The preview samples the host renderer
at 10 fps. Run `gmake cornell-preview` with ImageMagick installed to
rebuild the GIF in `build/distribution`. This checks 400 sampled poses.
Emulated display rates are measured separately below.

The first 20 seconds use the room and `RESPONSE_CORNELL`. The two wall
colors, floor shadows and ceiling emitter are authored inks. There is no
radiosity solver. A synchronous black frame clears the captions before
the palette switches. The same MOD continues through the transition.

*After Hours* uses `RESPONSE_STUDIO` for the next 20 seconds. Lua transforms
two copies of the arm around separate pivots. It steers a rectangular lamp
towards the cube and passes the changing direction to `light3()`. The
height of the cube centre is the floor height plus the sum of the absolute
values of the Y row of its rotation matrix. This keeps the supporting
corner on the desk while the cube tips. The light patch and contact shadow
are flat geometry. Only the cube uses the moving light for face colors.

The 68020 allocates 25,884 bytes of public scratch per program that uses
the renderer. On these runs the OS placed it in Chip RAM on the stock
machine and in Fast RAM on the expanded machine. Bitmaps stay in Chip RAM.
Convex quads use their four exterior edges. If rounding changes convexity,
the triangle path preserves the original coverage. A row can hold 40
color transitions. The worker reserves the worst case before appending
a mesh. Overflow falls back to ordered primitives. Each lamp frame
transforms 90 vertices across six instances, then issues one resolved
batch with four clears and four fills.

### Paired runs

Run `gmake a1200-compare A1200_SCENES="cornell-sync cornell graphics"`.
The harness changes the two `flip3()` calls to `flip()` for the control
and checks both native binaries against their respective host encodings.
Each cell below is one PAL A1200 FS-UAE run with 2 MiB of Chip RAM and
the bundled four-channel MOD. The palette switch provides the split time.
The room interval includes the black transition. The lamp interval includes
the new caption. Each row counts only the mesh images in that interval.

| Scene | Fast RAM | Blocking frames | Blocking fps | Early frames | Early fps |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cornell Box | 0 | 101 | 5.01 | 114 | 5.63 |
| Cornell Box | 4 MiB | 127 | 6.29 | 166 | 8.21 |
| After Hours | 0 | 126 | 6.35 | 157 | 7.91 |
| After Hours | 4 MiB | 164 | 8.28 | 225 | 11.35 |

The worker began the next mesh while replies were pending 268 times
on Chip RAM and 388 times with Fast RAM. Both controls recorded zero.
All runs recorded zero PF2 copies and four PIXEL conversions, one per
caption per hidden bitmap. The 25 fps target remains open. Profile row
painting and seed writes separately before changing the DMA schedule.

`gmake cornell-test` compares the native row output with ordered CPU
triangles at 160 timestamps. It also checks wire edges, clipping, light
extremes and guarded code against the GNU assembler. The graphics test
reads back a fixed Cornell pose after WIRE and a pair of solid cubes.
Use `gmake cornell-adf` for a dedicated boot disk and `gmake cornell-fs-uae`
for a complete run with the release executable.

## Scheduling one frame

The CPU and blitter share Chip RAM with the display, Copper, hardware sprites
and Paula. There is one 68020. Two Exec tasks give us supervision, while
useful overlap comes from starting DMA and continuing independent CPU work.
Keep ownership of every live blit in the drawing owner. The worker can
independently prepare transforms, clipping and colors in CPU memory.

The [paired Orbys experiment](MIGA-80-orbys.md#comparaison-avec-et-sans-fast-ram)
also found time between the buffer request and the two Intuition replies.
Starting the next 64 projections in that interval raised the stock PAL
emulator result from 12.32 to 16.40 frames/s. The drawing owner still
finishes every blit before requesting the swap. The indexed renderer now uses that interval for transforms and row events.
Do not let the next raster pass touch either bitmap until both replies arrive.
Keep this schedule opt-in while evaluating its effect on `time()` and music cues.

At Standard rate, aim to display frame N at VBlank 0 and frame N+1 at
VBlank 2. VBlank 1 is a checkpoint for unfinished geometry, raster work
and audio service. Start preparing the hidden bitmap as soon as it is safe.
Queue the swap early enough to meet the display driver's cutoff. Measure
that cutoff independently of the time the last pixel was written.

| Phase | CPU work | Blitter work | Dependency |
| --- | --- | --- | --- |
| Acquire the hidden bitmap | Latch input, time and instance state | Finish the previous owner's operation | Both display and safe replies received |
| Prepare | Build the matrix, rotate normals, cull and transform shared vertices | Start clearing the hidden PF2 region | The clear may overlap register-heavy math |
| Set up | Clip, project and prepare ordered row events | Finish the clear or process the previous independent mask | Await the clear before touching its destination |
| Rasterize | Resolve spans and seed plane N+1, or prepare the next face | Fill plane N or composite the previous mask | Distinct planes or scratch blocks, no shared word being written |
| Publish | Complete PF1 overlays, service input and music, request a flip | Drain every write to the hidden bitmap | Present both playfields together, then await reuse permission |

Use one synchronous renderer as a control. Compare it with the above schedule
and with a CPU planar span writer for short faces. For WIRE, compare the cost
of four line-mode setups against CPU bit writes by length and octant. Keep
two scratch blocks only when measured overlap pays for the second allocation.
Preserve ordering
across mixed `line`, `tri`, text and mesh commands. A draw that reads or
modifies a pending target must wait for its dependency. A missed deadline
repeats the last complete frame. Never expose a partial frame or run audio
from the render count.

### Map the DMA window

1. Capture the effective display mode, `DDFSTRT`, `DDFSTOP`, plane count,
   modulos, scroll, `FMODE`, Copper moves, enabled sprite slots, Paula periods,
   `DMACONR` and `INTENAR` for each case. On the hosted Orbys run the Copper
   set `$0038` through `$00B8` and `FMODE=$0003`. Verify them again for 3D.
   [AGA fetch mode](https://shanson.com/spencer/Amiga-AA-Chipset.pdf#page=24)
   gives eight-byte bitplane fetches. Blitter channels still move 16-bit words.
2. Record raster position and E-clock at start, clear issue/completion,
   geometry end, first/last fill, wait entry/exit, flip request and confirmed
   display. Track CPU-only, DMA-only, overlapping and idle periods separately.
   Sample instrumentation overhead. A busy flag read can itself wait for the
   bus, especially under `BLITHOG`. Compare wall time against serialized runs.
3. Measure the same kernels starting before, inside and after the visible
   fetch window. Compare normal arbitration against `BLITHOG`. Favor math
   during heavy fetch and test moving long writes into lighter intervals.
   Do not assume vertical blank can hold a whole clear. Count refresh, Copper,
   audio, sprite, instruction and data accesses separately where observable.
4. Extend the [exclusive DMA matrix](graphics-exclusive-benchmark.md) with
   these kernels. Isolate display-off, four-plane single playfield, current
   eight-plane dual playfield, Copper, four-channel audio and a real PF1 overlay.
   A four-plane profile must remap PF2 into a single playfield with matching
   colors. Test it only for scenes that declare no overlay. A blank PF1 on
   the existing eight-plane screen is the control.

Use hosted execution to prove correctness with ESC, CIA-B playback and
Intuition buffer messages. The exclusive experiment needs its own VBlank,
input, timer, display handoff and recovery path. Keep `Disable()` confined
to the short transition windows in the existing takeover plan.

## Delivery order and decision gates

| Step | Deliverable | Advance when |
| --- | --- | --- |
| 1. Remove wasted traffic (0.4.2) | Defer PF2 preservation until a partial write or publication needs old pixels. Track the hidden bitmap as synchronized, modified or stale. | The cube performs zero preservation copies. Static PF2 survives PF1-only flips, partial writes, empty frames and the return to source. |
| 2. Compare clear policies | Benchmark full clears, previous bounds per hidden buffer, and plane splits. Track the old object from the last use of that buffer, usually two flips ago. | No trails when an object moves, shrinks, vanishes or crosses a word boundary. Unknown contents or a background change trigger a full clear. |
| 3. Prove geometry in native code (prototype) | Load one indexed cube and render WIRE and FLAT via the existing rasterizer. Replay the same 250 input times with music independently clocked. | Eight vertex transforms at most per instance before clipping. Check near-plane crossings, shared edges, both windings, degeneracy and light thresholds. Account for every intentional difference from the Lua fixture. |
| 4. Compare raster paths (in progress) | 0.4.3 implements resolved plane fills and overlaps clears with span preparation. Compare grouped face masks and CPU spans next. | Compare every PF2 pixel and untouched PF1 data. Keep frames 29 and 173 as regressions. Record setup, seeds, clears, waits and presentation in every result. |
| 5. Expose Lua calls (prototype) | Typed intrinsics, built-in resources, ABI bridges and the Cornell demo are available. Retain the original sample as the control. | Host, generated 68020 and FS-UAE agree. Test invalid handles, resource exhaustion, ESC during DMA, replays and controlled faults. |
| 6. Select a schedule | Run the wire cube, lit cube, the same mesh at several projected sizes, and a mixed PF1 HUD with the MOD. Test sparse and overlapping geometry separately. | Publish distributions and the supported workload on a physical stock PAL A1200. Keep Fast RAM results separate. |

Record vertices transformed, faces rejected, clipped primitives, row events,
covered pixels, rectangle words, bytes by channel, queue stalls, CPU time,
blitter occupancy, overlap, presentation latency and missed refreshes.
Report median, p95, worst frame, missed deadlines and peak Chip RAM, including
the largest free block. The two animation bitmaps already use 128 KiB. Count
the editor bitmap, existing scratch and chunky storage separately before
adding another 8 KiB mask or reserving event buffers.

Use the [project frame budgets](MIGA-80-specification-and-roadmap.md#153-cpu-budgets)
and [physical test procedure](physical-a1200-graphics-test.md). Standard gets
40 ms per frame and at most 32 ms of CPU work for 20% headroom. Turbo gets
20 ms and 16 ms respectively. Both require the final DMA write and publication
to meet the display deadline. Require a 30-minute stock-machine run with
no misses, tearing or music starvation, plus restoration and fault tests.
Publish the smallest scene that fails as well as the largest one that passes.
