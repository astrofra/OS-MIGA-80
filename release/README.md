# MIGA-80 reference floppy

`miga80-<version>.adf` is the reference **development preview**, a bootable
880 KiB OFS disk for a PAL Amiga 1200, 2 MiB Chip RAM, Kickstart 3.0/3.1.
Its boot block opens a black screen while the application loads.
It shows the RGB-accented logo with a 3.2-second glitch intro and a procedural
“A–MI–GA” jingle, then opens the graphical file selector at `SYS:demos`.
The intro runs once per application launch, before the file workflow appears;
Ctrl+O, F5 and returns to the source do not replay it.
ESC or a left click skips the intro; CTRL-Q exits.

- `default.lua`: Mandelbrot fractal.
- `layers.lua`: PIXEL and PLANAR drawing.
- `cube.lua`: rotating wireframe cube, hardware blitter, ten seconds.
- `cube-chunky.lua`: the same cube with CPU lines and Kalms C2P.
- `cube-solid.lua`: two-axis cube with lit solid faces, direct blitter fill, ten seconds.
- `cube-solid-chunky.lua`: the same solid cube with ASM spans and Kalms C2P.
- `color-responses.lua` shows palette and dithering variations.
- `cornell.lua` runs the [Cornell Box and After Hours](../documentation/MIGA-80-planar-3d-roadmap.md#two-scene-demo)
  in one 40-second program. The room uses fixed colors. The second scene
  uses a moving lamp to light a rocking cube.
- `orbys.lua` is a one-minute Lua adaptation of selected effects from
  [Orbys by POD](https://www.pouet.net/prod.php?which=66974). It generates a
  sphere on the sprite sheet, then draws a 4 × 4 × 4 grid with masked blits.
  See [the sprite API](../documentation/MIGA-80-drawing-primitives.md#sprite-sheet-and-object-list)
  and [the measurements](../documentation/MIGA-80-orbys.md).

Cornell, Orbys and both solid cubes play `SYS:mods/93_10_12_A_SYNTH_1.mod` through the CIA-timed
ptplayer replayer. Playback stops on completion or ESC. See the
[Lua music API](../documentation/MIGA-80-mod-playback.md).

Starting with 0.4.2, a full PLANAR clear skips the pending background copy.
Existing programs keep their drawings across flips, including frames that
only update sprites. See [PLANAR persistence](../documentation/MIGA-80-drawing-primitives.md#planar-persistence-across-flips).

In 0.4.3 the solid PLANAR cube uses the same Lua source. The CPU resolves
the visible colors and the blitter fills each plane once. See the
[batch rules](../documentation/MIGA-80-drawing-primitives.md#planar-triangle-batches)
and [timings with the MOD](../documentation/MIGA-80-planar-3d-roadmap.md#timed-cube-with-music).

In 0.4.4 the O1 compiler uses [exact shifts for division by constant powers of two](../documentation/MIGA-Lua-optimization-strategy.md#power-of-two-division-on-the-solid-cube).
Lua programs keep their usual `/` and `/=` syntax and signed quotients
still truncate toward zero. The solid cube reached 12.25 frames/s in
FS-UAE with music. The 64 balls in Orbys stayed near 12.35 frames/s.

In 0.5.0, `draw3()` transforms indexed meshes in CPU memory. Consecutive
flat meshes after a zero clear can share one four-plane fill. `flip3()`
starts the next set of geometry calculations while the screen change is
pending. The original `flip()` remains synchronous.

Click to select and double-click to load. F5 runs the displayed source.
While a compiled program runs, MIGA-80 hides the pointer and ignores mouse
clicks. The pointer returns on completion, ESC or a controlled runtime fault.
ESC also returns to the source. Ctrl+O or **OPEN** reopens the selector.
The LORES source view is editable: arrows move, Shift+arrows select,
Ctrl+C/Ctrl+X/Ctrl+V use the internal clipboard, Ctrl+S saves, and
Shift+Ctrl+S opens Save As. CTRL-Q exits with unsaved-change protection.
Documents are limited to 16 KiB and scroll beyond the 64 × 30 viewport. The
planned HIRES editor is not included yet. See the disk's `README.TXT` for
navigation, file-safety behavior, runtime details and current source limits.

The versioned filename prevents emulators from reusing a cached older image.
The matching versioned manifest records the image SHA-256 and every packaged payload.
The repository-root `VERSION` file is the single source for both names; changing
it is enough for the next `gmake release` to create a new pair of artifacts.
These files belong in version control; `gmake clean` leaves `release/` intact.
No Kickstart ROM, Workbench files, test fixtures or benchmark reports are included.
Normal use writes diagnostics to RAM only.

Rebuild and validate from the repository root:

```sh
gmake release
gmake release-intro-fs-uae
gmake release-fs-uae
gmake orbys-fs-uae
gmake cornell-fs-uae
gmake solid-cube-fs-uae solid-cube-chunky-fs-uae
```

The builder packages every `assets/demo/*.lua`, checks the OFS structure and
compares extracted payloads byte for byte. The emulator test uses a separate
copy with temporary fixtures; it never writes to this reference image.
The current validation runs on FS-UAE PAL A1200 / 2 MiB Chip / no Fast RAM.
Physical Amiga feedback is still pending. This preview is not the completed
version 1 described by the roadmap.
