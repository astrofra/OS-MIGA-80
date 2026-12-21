# MIGA Lua Native ABI 0.6

**Status:** frozen bootstrap exact-width scalar, signed Q16.16 fixed point,
explicit fixed/integer conversion, immutable string/symbol, register, stack,
and controlled-fault core

This is the private calling convention between generated MIGA Lua functions
and the trusted MIGA-80 runtime. It is not the Amiga C ABI, an AmigaOS ABI, or
part of the source-cartridge format. Version 0.6 freezes the rules needed by
the compiler bootstrap, exact-width integer normalization, fixed-point
representation and arithmetic, immutable literal pool, register allocator,
and source-located numeric runtime faults. It retains the ABI 0.5 calling
convention and adds the checked `i32`-to-`fix` conversion fault.

## Target and value representation

- Generated instructions target user-mode 68EC020/68020 without an FPU or MMU.
- `i8`, `u8`, `i16`, `u16`, and `i32` occupy one 32-bit data register or one
  four-byte aligned scalar slot at this ABI boundary.
- A stored or transferred `i8`/`i16` value is sign-extended to 32 bits. A stored
  or transferred `u8`/`u16` value is zero-extended. Non-canonical high bits are
  invalid on function entry and may not cross a generated call boundary.
- Ordinary integer arithmetic wraps modulo 2^8, 2^16, or 2^32 according to the
  declared type, then restores that canonical sign/zero extension.
- `fix` is a signed two's-complement Q16.16 scalar in one 32-bit data register
  or four-byte scalar slot. Its exact range is -32768 through
  32767 + 65535/65536. Every 32-bit pattern is a canonical `fix` value.
- `fix` addition, subtraction, and negation wrap modulo 2^32. Multiplication
  forms the exact signed 64-bit product, takes bits 16 through 47 (equivalent
  to division by 65536 rounded toward negative infinity), and then keeps the
  low 32 bits. This deliberately matches the compact 68020
  `MULS.L`/word-extraction sequence and is identical in the host oracle.
- `fix` division computes the signed mathematical quotient
  `(dividend * 65536) / divisor`, truncates it toward zero, and keeps its low
  32 bits. The native sequence divides unsigned magnitudes in two bounded
  steps so even a quotient outside signed or unsigned 32-bit range has the
  specified wrapping result. A zero divisor is a controlled fault.
- `fix(i32)` is explicit and exact only for integer inputs from -32768 through
  32767 inclusive. It shifts the canonical 32-bit input left by 16. A
  provably out-of-range constant is rejected; a dynamic out-of-range value is
  controlled fault 2.
- `i32(fix)` is explicit, truncates toward zero, and always fits because the
  integral part of Q16.16 is in the `i32` range. Neither direction is implicit.
- Signed integer division truncates toward zero. A type's minimum value divided
  by `-1` wraps to that minimum value. Unsigned types use unsigned division;
  division by zero is a controlled fault for both forms.
- `bool` occupies a 32-bit scalar: false is exactly zero and true is exactly
  one. Other values are not valid stored Boolean values.
- `symbol` occupies a 32-bit scalar. Zero is invalid; nonzero values are opaque,
  collision-free IDs assigned by the cartridge-wide immutable pool. They are
  not exposed as language integers.
- `string` occupies one 32-bit address value pointing to its immutable inline
  descriptor, defined below.
- The condition-code register is caller-saved and carries no source-language
  value across a call.

The four-byte scalar-slot rule does not freeze in-memory aggregate layout.
Future arrays and records may pack `i8`/`u8` elements into bytes and
`i16`/`u16` elements into words, with explicit extension on load; that layout
will receive its own versioned contract.

## Register contract

| Register | ABI 0.6 role | Preservation |
|---|---|---|
| `D0-D2` | First three scalar arguments; `D0` scalar result | Caller-saved |
| `D3-D7` | Allocatable scalar values | Callee-saved |
| `A0-A1` | First two address-class arguments; `A0` address result | Caller-saved |
| `A2-A4` | Allocatable address values | Callee-saved |
| `A5` | Immutable runtime-context pointer | Callee-saved and reserved |
| `A6` | Optional frame pointer | Callee-saved |
| `A7` | Stack pointer | Special; restored by the call/return sequence |

Arguments are assigned from left to right within their type class. Mixed
scalar/address signatures therefore advance the two register sequences
independently. `i8`, `u8`, `i16`, `u16`, `i32`, `fix`, `bool`, and `symbol` use the
scalar class; `string` uses the address class. A signature may therefore have
at most three scalar and two address parameters in any source order.
There are no stack arguments in ABI 0.6. A signature that exhausts either
register class must be rejected until a later ABI version defines aggregates
and stack argument placement.

Generated code preserves `A5` and may read its first long word at offset zero,
which ABI 0.2 introduced as the non-null controlled-fault handler address.
ABI 0.6 retains it unchanged. The Mandelbrot vertical slice additionally
defines the first compatible graphics-service profile:

| Offset | Profile field |
|---:|---|
| `0` | Existing non-returning controlled-fault handler |
| `4` | Trusted `pset` shim address |
| `8` | Active 256 x 256 byte-per-pixel buffer, private to the shim |

Code that does not use a graphics intrinsic still requires only the original
four-byte core context. A function containing `pset` requires the twelve-byte
graphics profile. Generated code reads the service address at `4(A5)` and
calls it with `x`, `y`, and canonical `u8` color in `D0`, `D1`, and `D2`.
The shim may clobber `D0-D2`, `A0-A1`, and condition codes and must preserve
all other MIGA-80 callee-saved state. Addresses used by the Musashi harness
are test configuration and are not ABI constants.

The compatible guarded profile extends the context to 36 bytes. Offsets and
fault codes are shared with the assembly trampoline in `compiler/abi/runtime.h`:

| Offset | Guarded profile field |
|---:|---|
| `12` | Mutable unsigned backward-transfer budget |
| `16` | Dedicated generated-stack top |
| `20` | Saved host stack pointer, owned by the trampoline |
| `24` | Last fault/stop code; zero on normal completion |
| `28` | Fault source line |
| `32` | Fault source column |

Guarded O1 emission requires this profile even without graphics. Each backward
edge checks for zero before decrementing, changes only CCR on the permitted
path, and reports fault 3 through the core handler on exhaustion. Unguarded
O0/O1 oracle images retain their original context requirements.

The optional drawing profile extends the guarded prefix to 164 bytes.

| Offset | Drawing profile field |
|---:|---|
| `36` | `layer` handler: D0 = PLANAR (0), PIXEL (1) or OBJECTS (2) |
| `40` | `line_start` handler: D0/D1/D2 = x0/y0/color |
| `44` | `line_end` handler: D0/D1 = x1/y1 |
| `48` | Private drawing-surface pointer used by trusted shims |
| `52` | `sin` handler: D0 = Q16.16 radians, returns Q16.16 in D0 |
| `56` | `cos` handler: same signature as `sin` |
| `60` | `time` handler: no arguments, returns Q16.16 seconds in D0 |
| `64` | `cls` handler: D0 = u8 color, no result |
| `68` | `flip` handler: no arguments or result |
| `72` | `tri_middle` handler: D0/D1 = x1/y1 |
| `76` | `tri_end` handler: D0/D1 = x2/y2 |
| `80` | `music_play` handler: D0 = bounded u8 constant-pool resource index |
| `84` | `music_stop` handler: no arguments or result |
| `88` | `music_position` handler: returns i32 next-row position, or -1 |
| `92` | `music_mute` handler: D0 = u8 channel mute mask |
| `96` | Private music-owner pointer used by trusted shims |
| `100` | `color_response` handler: D0 = bounded u8 profile ID |
| `104` | `print_start` handler: D0/D1/D2 = string resource/x/y |
| `108` | `print_end` handler: D0 = u8 color |
| `112` | `sget` reads D0/D1 = x/y and returns the raw u8 ink in D0 |
| `116` | `sset` takes D0/D1/D2 = x/y/ink |
| `120` | `pal` takes D0/D1 = source ink/destination ink |
| `124` | `palt` takes D0/D1 = source ink/transparent flag |
| `128` | `spr_flags` takes D0/D1 = horizontal/vertical mirror flags |
| `132` | `spr_size` takes D0/D1 = width/height in cells |
| `136` | `spr` queues D0/D1/D2 = tile/x/y |
| `140` | `view3` takes Q16.16 focal length, near and far distances in D0/D1/D2 |
| `144` | `pos3` takes Q16.16 translation in D0/D1/D2 |
| `148` | `rot3` takes Q16.16 radians in D0/D1/D2 |
| `152` | `light3` takes a Q16.16 light vector in D0/D1/D2 |
| `156` | `draw3` takes a u8 mesh ID and u8 mode in D0/D1 |
| `160` | `flip3` presents both layers and permits early worker release, with no arguments |

`mesh("name")` resolves to an immediate byte at compile time. The renderer
accepts handles 1 through 6 in the [built-in catalog](MIGA-80-planar-3d-roadmap.md#lua-contract).
`FLAT` and `WIRE` encode 0 and 1. Only the six runtime calls above extend
the optional context. The guarded prefix and all previous offsets are unchanged.

`spr` evaluates its arguments in source order. The three ordered effects
`spr_flags`, `spr_size` and `spr` consume the normalized arguments from the
top of the O0 stack. O1 uses the same service order. Sizes default to one
cell per axis and both mirror flags default to false.

`layer(PLANAR)`, `layer(PIXEL)` and `layer(OBJECTS)` use symbolic names. A source
`line(x0,y0,x1,y1,color)` evaluates all arguments before the two ordered calls;
the split preserves the three-scalar-register ABI. Both services have the same
clobber contract as `pset`. Neither returns a value. The extended pset shim
uses the surface's current layer; PIXEL remains the initial selection. Legacy
pset-only runtime fixtures keep their original context and assembly service.
`print("literal",x,y,color)` is similarly split into two ordered effects so its
four source arguments fit the three-scalar-register ABI. The first effect
captures the bounded constant-pool resource and coordinates; the second submits
the color and draw request.
Programs with live drawing, trig or clock calls other than pset reserve an additional 1,024 stack bytes
for trusted C helpers. Values live across any call survive its caller-saved
clobbers; returning calls produce a newly allocated value from D0. See
[drawing primitives](MIGA-80-drawing-primitives.md) and
[animation semantics](MIGA-80-cube-animation.md).
`music_play` accepts only a literal path in Lua; the host preloads that pool
entry and the generated code passes its index, never a file handle or pointer.
See [music API and resource lifetime](MIGA-80-mod-playback.md).

## Stack and frame contract

- The stack grows toward lower addresses and has no red zone.
- `A7` is four-byte aligned immediately before a call and on callee entry. A
  68020 `BSR` or `JSR` pushes a four-byte return PC and retains this alignment.
- On entry, `(A7)` is the return PC. A framed function uses
  `link.w A6,#-frame_size`; saved `A6` is then at `0(A6)` and the return PC at
  `4(A6)`.
- Frame size is a multiple of four and at most 32,768 bytes in ABI 0.6. Locals
  and spills use negative offsets from `A6`.
- A leaf may omit the frame and leave `A6` untouched.
- Before `RTS`, a function restores every callee-saved register and restores
  `A7` to its entry value. After `RTS`, the caller observes its pre-call `A7`.

The shipping vertical runtime enters generated code on a dedicated guarded
4 KiB stack after checking the direct encoder's conservative stack requirement.
The compiler uses its separate 32 KiB stack. Hosted supervision adds a 4 KiB
worker C stack above the generated stack in one guarded allocation whose bounds
are registered with Exec. Normal return and controlled faults restore the
worker's C stack; asynchronous Escape removes the worker before the owner frees
either stack. Future user-call depth and exclusive-mode stop checks remain
extensions; synthetic Musashi stack addresses are not ABI constants.

## Calls and returns

A caller may not retain live values in `D0-D2`, `A0-A1`, or the condition codes
across a call. A callee may use those resources without saving them. `D3-D7`,
`A2-A5`, and a used `A6` must be restored exactly. A scalar function returns
one value in `D0`; a `string` function returns its descriptor address in `A0`;
a `void` function has no register result.

Multiple returns are excluded from language version 1. Address values other
than immutable strings, stack arguments, varargs, general runtime-service IDs,
and ordinary calls remain unavailable and require an explicit compatible
extension or ABI version bump before compiler code may emit them.

The Amiga C ABI is a separate boundary. The hosted runtime trampoline saves
the C environment before installing `A5`; in particular, it preserves `D2`
because GCC treats it as callee-saved even though generated MIGA-80 code may
freely clobber it. It restores that state before returning to C.

## Controlled fault contract

The long word at `0(A5)` is the address of a trusted, non-returning runtime
fault handler. Generated code enters it with:

| Register | Fault input |
|---|---|
| `D0` | Stable fault code, defined below |
| `D1` | One-based source line |
| `D2` | One-based source column |
| `A0` | Scratch register holding the handler address |

The defined ABI 0.6 fault codes are:

| Code | Meaning |
|---:|---|
| `1` | Numeric division by zero |
| `2` | Explicit numeric conversion out of range |
| `3` | Execution budget exhausted (guarded profile) |
| `4` | User stop, recorded by the hosted supervisor after removing its worker |

Code 4 is an asynchronous execution outcome, not a generated fault-handler
call. The owner records it in the guarded context with line and column zero;
no source location is inferred from the interrupted PC. It abandons the worker
stack rather than unwinding through the runtime trampoline. The UI returns
directly to the source with `STOPPED`; context size and calling convention are
unchanged. See [workflow robustness](MIGA-80-workflow-robustness.md).

A function with a dynamic divisor tests it before the selected integer or
fixed-point division sequence. Its cold fault site loads `D1` and `D2`, joins
a shared function-local tail that loads `D0`,
then performs `movea.l 0(A5),A0` and `jmp (A0)`. It never relies on the CPU's
native divide-by-zero exception. A divisor proven to be a nonzero constant has
no guard or fault site; a divisor proven to be zero is rejected by the
compiler. A `fix(i32)` not otherwise proven safe similarly uses a biased
unsigned range check before shifting; each failing site passes its source
location to a shared function-local conversion-fault tail. A constant outside
the accepted range is rejected during compilation. `i32(fix)` cannot fault.

The handler does not return through the generated function's active frame. The
shipping runtime trampoline restores its saved host stack and the full Amiga C
preserved register set before returning the fault code to MIGA-80. The ordinary
compiler tests retain a private fault sentinel. The workflow suite additionally
executes the real trampoline, including an abandoned frame on the private stack.

## Immutable `string` and `symbol` ABI

A `string` is an immutable byte sequence, not a NUL-terminated C string. Its
32-bit value points to a four-byte-aligned inline descriptor in read-only
cartridge storage:

```text
offset +0  u32 byte_length, big-endian
offset +4  byte payload[byte_length]
           padding before the next aligned descriptor, if needed
```

The payload may contain zero and is never mutated. The compiler emits literal
addresses with PC-relative `LEA`, so extracting the generated `.text` as a flat
image leaves no literal relocation behind. Equal decoded literals are
deduplicated. The cartridge pack/link step must extend that canonicalization
across separately compiled functions: every equal live string value in one
cartridge must have the same descriptor address. Consequently `==`, `~=`, and
`!=` are constant-time pointer comparisons, not byte loops. Passing a distinct
descriptor with equal bytes violates this canonical-value contract.

A `symbol` is an opaque nonzero 32-bit scalar ID interned from a compile-time
string. IDs are collision-free identities, not hashes; equality is one 32-bit
comparison and ordering/arithmetic are invalid. The bootstrap's single-function
unit assigns IDs in first-occurrence order among symbol literals. The future
cartridge pack/link step must merge names and rewrite IDs deterministically
before multiple compilation units can call one another. Symbol spelling is not
part of the runtime value.

Source literals accept single or double quotes and the escapes `\\`, `\'`,
`\"`, `\n`, `\r`, `\t`, `\0`, and `\xNN`. `symbol("name")` is the explicit
compile-time constructor. There is no implicit or explicit runtime conversion
between `string` and `symbol` in ABI 0.6.

The current bounded compiler arena permits at most 32 deduplicated entries and
1,024 decoded payload bytes per function. Those are bootstrap compiler limits,
not descriptor-field limits; changing them does not change the ABI layout.

## Executable conformance

`compiler/abi/abi.h` and `compiler/abi/abi.c` are the machine-readable source
of this register contract. The GNU assembly renderer obtains argument register
names from it. The Musashi runner obtains its callee-saved set from it, gives
`A5` a valid synthetic context address, checks four-byte stack alignment,
measures maximum callee stack use, and uses a negative control to prove that a
modified saved register is detected. The `-O0` typed-local corpus exercises a
20-byte `A6` frame with parameter slots followed by source-local slots; its
optimized counterpart erases those slots when values remain in registers. The
generated spill fixture additionally exercises a 12-byte `A6` frame, direct
negative-offset reloads, and preservation of `D3-D7/A6` across six edge
inputs. The conditional corpus exercises canonical Boolean arguments and
results, all six integer comparisons, conditional branches, nested CFG joins,
and CFG-aware coalesced `phi` edge slots. The loop corpus exercises backward
branches through a dedicated single latch, one exit target, loop-carried `phi`
values, and parallel edge transfers. Fall-through jump elision prevents that
normalized shape from adding a redundant branch per iteration. A genuine
two-value exchange on the latch proves that the backend preserves one old
value in a four-byte temporary before rewriting the cyclic destinations; the
optimized case uses a 20-byte `A6` frame and reaches 28 bytes of callee stack
including saved registers and the linked frame. The separate loop-control
corpus verifies binary `break`/`continue` funnels and reaches 32 bytes at both
optimization levels. The signed-division corpus verifies native `DIVS.L`,
truncation toward zero, wrapping `INT32_MIN / -1`, guard removal for known
nonzero divisors, and two source-located division-by-zero faults through the
`A5` handler contract.
The exact-width corpus additionally verifies canonical signed and unsigned
arguments/results, per-width wraparound, `DIVS.L` versus `DIVU.L`, signed versus
unsigned condition codes, and source-located zero-divisor faults at both
optimization levels.
The immutable-value corpus verifies decoded-literal deduplication, `string` and
`symbol` joins, pointer/ID equality, PC-relative pool loads with no object
relocations, and both paths under Musashi at `-O0` and `-O1`. Mixed signatures
and an address result are additionally checked in the host backend tests.
The fixed-point corpus verifies exact and non-exact decimal inputs, negative
multiplication rounding, wrapping, CFG joins, `D7` preservation in O1, and
the same raw Q16.16 results from the typed-IR oracle and both generated images.
The fixed-division corpus additionally verifies truncation toward zero for all
sign combinations, quotient wrapping beyond 32 bits, statement-only `/=`,
`D6-D7` preservation, and two source-located zero-divisor faults at both
optimization levels.
The explicit-conversion corpus verifies `fix(i32)` at both inclusive bounds,
positive and negative `i32(fix)` truncation toward zero, constant folding,
and two source-located out-of-range faults at both optimization levels. The
optimizer retains a checked conversion whose result is overwritten because
the fault remains observable.
The call-survival corpus passes `x`, `y`, and `color` in `D0-D2`, invokes the
`pset` entry at `4(A5)`, and then returns `x + y`. Its Musashi service mock
deliberately overwrites `D0-D2/A0-A1`; both the GNU O1 route and the
byte-identical 36-byte direct O1 image still return 12 for inputs 7 and 5,
proving that call-crossing values were moved to preserved `D3/D4`.

Run the host contract and generated-code checks with:

```sh
gmake compiler-abi-test miga68k-test compiler-execute-test compiler-spill-test
gmake compiler-call-test
```

`tri(x0,y0,x1,y1,x2,y2,color)` evaluates its seven arguments in source order,
then calls `line_start(x0,y0,color)`, `tri_middle(x1,y1)` and `tri_end(x2,y2)`.
All three are ordered effects with the existing D0-D2/A0-A1 clobber contract.
The last call rasterizes the whole triangle. The owner retains edge scratch;
no triangle arrays are allocated on the generated worker stack.
