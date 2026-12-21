#!/usr/bin/env -S LC_ALL=C LANG=C bash

set -euo pipefail

MIGA80_PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MIGA80_LOCAL_CONFIG="${MIGA80_LOCAL_CONFIG:-$MIGA80_PROJECT_ROOT/config/fs-uae/local.env}"
MIGA80_SOURCE_ADF="${1:-$MIGA80_PROJECT_ROOT/build/distribution/miga80-source-view.adf}"
MIGA80_EXPECTED="${2:-$MIGA80_PROJECT_ROOT/tests/smoke/source-view-adf/expected.txt}"
MIGA80_MODE="${3:-SOURCE}"
MIGA80_OUTPUT="${MIGA80_FS_UAE_OUTPUT:-$MIGA80_PROJECT_ROOT/build}"
MIGA80_RUN_DIR="$MIGA80_OUTPUT/fs-uae-demo-adf"
MIGA80_RUN_ADF="$MIGA80_RUN_DIR/miga80-source-view-run.adf"
MIGA80_SNAPSHOT_ADF="$MIGA80_RUN_DIR/poll-snapshot.adf"
MIGA80_CONFIG="$MIGA80_RUN_DIR/a1200-pal-source-view.fs-uae"
MIGA80_REPORT="$MIGA80_OUTPUT/reports/source-view-adf-fs-uae.txt"
MIGA80_CANDIDATE_REPORT="$MIGA80_RUN_DIR/candidate-report.txt"
MIGA80_TEST_STARTUP="$MIGA80_RUN_DIR/Startup-Sequence.test"
MIGA80_TIMEOUT_SECONDS="${MIGA80_FS_UAE_TIMEOUT_SECONDS:-45}"
MIGA80_FAST_MEMORY="${MIGA80_FS_UAE_FAST_MEMORY:-0}"
MIGA80_C2P_BACKEND="${MIGA80_C2P_BACKEND:-DEFAULT}"
MIGA80_EMULATOR_PID=""

stop_emulator() {
  local attempt

  if [ -z "$MIGA80_EMULATOR_PID" ] ||
     ! /bin/kill -0 "$MIGA80_EMULATOR_PID" 2>/dev/null; then
    return
  fi
  /bin/kill -INT "$MIGA80_EMULATOR_PID" 2>/dev/null || true
  for attempt in {1..20}; do
    if ! /bin/kill -0 "$MIGA80_EMULATOR_PID" 2>/dev/null; then
      wait "$MIGA80_EMULATOR_PID" 2>/dev/null || true
      return
    fi
    /bin/sleep 0.25
  done
  /bin/kill -TERM "$MIGA80_EMULATOR_PID" 2>/dev/null || true
  wait "$MIGA80_EMULATOR_PID" 2>/dev/null || true
}

cleanup() {
  stop_emulator
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

for command in fs-uae xdftool xdfscan; do
  if ! command -v "$command" >/dev/null 2>&1; then
    printf 'Required command not found: %s\n' "$command" >&2
    exit 1
  fi
done

if [ ! -f "$MIGA80_LOCAL_CONFIG" ]; then
  printf 'Local FS-UAE configuration not found: %s\n' "$MIGA80_LOCAL_CONFIG" >&2
  exit 1
fi
if [ ! -f "$MIGA80_SOURCE_ADF" ]; then
  printf 'MIGA-80 demo ADF not found: %s\n' "$MIGA80_SOURCE_ADF" >&2
  exit 1
fi
if [ ! -f "$MIGA80_EXPECTED" ]; then
  printf 'Expected boot report not found: %s\n' "$MIGA80_EXPECTED" >&2
  exit 1
fi

# shellcheck disable=SC1090
source "$MIGA80_LOCAL_CONFIG"
MIGA80_KICKSTART="${MIGA80_FS_UAE_KICKSTART:-\
${MIGA80_KICKSTART_30:-${MIGA80_KICKSTART_31:-}}}"
if [ -z "$MIGA80_KICKSTART" ] ||
   { [ "$MIGA80_KICKSTART" != AROS ] &&
     [ ! -f "$MIGA80_KICKSTART" ]; }; then
  printf 'Configure a licensed A1200 Kickstart 3.0 or 3.1 ROM.\n' >&2
  exit 1
fi

case "$MIGA80_TIMEOUT_SECONDS" in
  ''|*[!0-9]*)
    printf 'MIGA80_FS_UAE_TIMEOUT_SECONDS must be a positive integer.\n' >&2
    exit 1
    ;;
esac
if [ "$MIGA80_TIMEOUT_SECONDS" -eq 0 ]; then
  printf 'MIGA80_FS_UAE_TIMEOUT_SECONDS must be greater than zero.\n' >&2
  exit 1
fi
case "$MIGA80_FAST_MEMORY" in
  ''|*[!0-9]*)
    printf 'MIGA80_FS_UAE_FAST_MEMORY must be a non-negative integer.\n' >&2
    exit 1
    ;;
esac
MIGA80_C2P_ARGUMENT="C2P=$MIGA80_C2P_BACKEND"
case "$MIGA80_C2P_BACKEND" in
  DEFAULT) MIGA80_C2P_REPORT_NAME=default; MIGA80_C2P_ARGUMENT="" ;;
  MASK32) MIGA80_C2P_REPORT_NAME=mask32 ;;
  KALMS) MIGA80_C2P_REPORT_NAME=kalms ;;
  REFERENCE) MIGA80_C2P_REPORT_NAME=reference ;;
  *) printf 'Unknown C2P backend: %s\n' "$MIGA80_C2P_BACKEND" >&2; exit 1 ;;
esac
MIGA80_C2P_EXPECTED="$MIGA80_C2P_REPORT_NAME"
if [ "$MIGA80_C2P_BACKEND" = DEFAULT ]; then MIGA80_C2P_EXPECTED=kalms; fi

/bin/mkdir -p "$MIGA80_RUN_DIR" "$(dirname "$MIGA80_REPORT")"
/bin/cp "$MIGA80_SOURCE_ADF" "$MIGA80_RUN_ADF"
/bin/rm -f "$MIGA80_REPORT" "$MIGA80_CANDIDATE_REPORT" \
  "$MIGA80_SNAPSHOT_ADF"

case "$MIGA80_MODE" in
  SOURCE)
    printf '%s\n' \
      'MIGA80:MIGA80 MIGA80:DATA/DEFAULT.LUA MIGA80:BOOTED.TXT' \
      >"$MIGA80_TEST_STARTUP"
    ;;
  BROWSE)
    # Same boot command as the reference release, except that the ready
    # report is written back to the test floppy so the harness can observe it.
    printf '%s\n' \
      'SYS:MIGA80 SYS:demos/default.lua SYS:BOOTED.TXT BROWSE' \
      >"$MIGA80_TEST_STARTUP"
    ;;
  INTROTEST)
    printf '%s\n' \
      'SYS:MIGA80 SYS:demos/default.lua SYS:BOOTED.TXT INTROTEST' \
      >"$MIGA80_TEST_STARTUP"
    ;;
  BROWSERTEST)
    printf '%s\n' \
      'SYS:MIGA80 SYS:demos/default.lua SYS:BOOTED.TXT BROWSERTEST' \
      >"$MIGA80_TEST_STARTUP"
    python3 "$MIGA80_PROJECT_ROOT/scripts/prepare-browser-test.py" "$MIGA80_RUN_ADF"
    ;;
  ORBYS)
    case "${MIGA80_OBJECT_SCHEDULE:-}" in
      serial|overlap)
        extra=""
        if [ "$MIGA80_OBJECT_SCHEDULE" = overlap ]; then extra=" OVERLAP"; fi
        printf 'SYS:MIGA80 SYS:demos/orbys.lua SYS:BOOTED.TXT PLAY%s\n' "$extra" >"$MIGA80_TEST_STARTUP"
        ;;
      "")
        # Keep the autoboot command, redirect only its report to the test copy.
        xdftool "$MIGA80_RUN_ADF" type S/Startup-Sequence |
          sed 's@RAM:MIGA80-BOOTED.TXT@SYS:BOOTED.TXT@' >"$MIGA80_TEST_STARTUP"
        ;;
      *) printf 'Unknown object schedule %s\n' "$MIGA80_OBJECT_SCHEDULE" >&2; exit 1 ;;
    esac
    ;;
  CORNELL|CORNELL-SYNC)
    source_file=cornell.lua
    if [ "$MIGA80_MODE" = CORNELL-SYNC ]; then
      source_file=cornell-sync.lua
      xdftool -f "$MIGA80_RUN_ADF" write "${MIGA80_EXPECTED%.txt}.lua" "demos/$source_file"
    fi
    printf 'SYS:MIGA80 SYS:demos/%s SYS:BOOTED.TXT PLAY\n' "$source_file" >"$MIGA80_TEST_STARTUP"
    ;;
  LINES-PIXEL|LINES-PLANAR)
    xdftool -f "$MIGA80_RUN_ADF" write "${MIGA80_EXPECTED%.txt}.lua" demos/lines.lua
    printf '%s\n' 'SYS:MIGA80 SYS:demos/lines.lua SYS:BOOTED.TXT AUTORUN' \
      >"$MIGA80_TEST_STARTUP"
    ;;
  SOLIDTEST|SOLIDPIXELTEST)
    MIGA80_SOLID_FILE=cube-solid.lua
    if [ "$MIGA80_MODE" = SOLIDPIXELTEST ]; then MIGA80_SOLID_FILE=cube-solid-chunky.lua; fi
    printf '%s\n' \
      "SYS:MIGA80 SYS:demos/$MIGA80_SOLID_FILE SYS:BOOTED.TXT $MIGA80_MODE $MIGA80_C2P_ARGUMENT" \
      >"$MIGA80_TEST_STARTUP"
    ;;
  CUBETEST|CUBEPIXELTEST)
    cube_source=MIGA80:DATA/CUBE.LUA
    if [ "${MIGA80_BENCH_DISK:-0}" = 1 ]; then
      cube_source=SYS:demos/cube.lua
      if [ "$MIGA80_MODE" = CUBEPIXELTEST ]; then cube_source=SYS:demos/cube-chunky.lua; fi
    fi
    printf '%s\n' \
      "MIGA80:MIGA80 $cube_source MIGA80:BOOTED.TXT $MIGA80_MODE $MIGA80_C2P_ARGUMENT" \
      >"$MIGA80_TEST_STARTUP"
    ;;
  AUTORUN|SELFTEST|STOPTEST|GRAPHICSTEST)
    if [ "$MIGA80_MODE" = GRAPHICSTEST ] && [ "${MIGA80_BENCH_DISK:-0}" = 1 ]; then
      printf '%s\n' 'SYS:MIGA80 SYS:demos/default.lua SYS:BOOTED.TXT GRAPHICSTEST OVERLAP' \
        >"$MIGA80_TEST_STARTUP"
    else
      printf '%s\n' \
        "MIGA80:MIGA80 MIGA80:DATA/DEFAULT.LUA MIGA80:BOOTED.TXT $MIGA80_MODE $MIGA80_C2P_ARGUMENT" \
        >"$MIGA80_TEST_STARTUP"
    fi
    ;;
  GRAPHICSTEST_DIRECT)
    printf '%s\n' \
      'MIGA80:MIGA80 MIGA80:DATA/DEFAULT.LUA MIGA80:BOOTED.TXT GRAPHICSTEST NOSUPERVISOR' \
      >"$MIGA80_TEST_STARTUP"
    ;;
  AUTORUN_DIRECT)
    printf '%s\n' \
      'MIGA80:MIGA80 MIGA80:DATA/DEFAULT.LUA MIGA80:BOOTED.TXT AUTORUN NOSUPERVISOR' \
      >"$MIGA80_TEST_STARTUP"
    ;;
  *)
    printf 'Unknown source-view test mode: %s\n' "$MIGA80_MODE" >&2
    exit 1
    ;;
esac
xdftool -f "$MIGA80_RUN_ADF" \
  delete S/Startup-Sequence + \
  write "$MIGA80_TEST_STARTUP" S/Startup-Sequence >/dev/null

{
  printf '[fs-uae]\n'
  printf 'amiga_model = A1200\n'
  printf 'accuracy = 1\n'
  printf 'chip_memory = 2048\n'
  printf 'fast_memory = %s\n' "$MIGA80_FAST_MEMORY"
  printf 'ntsc_mode = 0\n'
  printf 'joystick_port_1 = none\n'
  printf 'automatic_input_grab = 0\n'
  if [ "$MIGA80_KICKSTART" != AROS ]; then
    printf 'kickstart_file = %s\n' "$MIGA80_KICKSTART"
  fi
  printf 'floppy_drive_0 = %s\n' "$MIGA80_RUN_ADF"
  printf 'writable_floppy_images = 1\n'
} >"$MIGA80_CONFIG"

fs-uae "$MIGA80_CONFIG" >"$MIGA80_RUN_DIR/fs-uae-output.txt" 2>&1 &
MIGA80_EMULATOR_PID="$!"

for ((second = 0; second < MIGA80_TIMEOUT_SECONDS; ++second)); do
  if ! /bin/kill -0 "$MIGA80_EMULATOR_PID" 2>/dev/null; then
    break
  fi
  /bin/sleep 1
  /bin/cp "$MIGA80_RUN_ADF" "$MIGA80_SNAPSHOT_ADF"
  if xdftool "$MIGA80_SNAPSHOT_ADF" type BOOTED.TXT \
       >"$MIGA80_CANDIDATE_REPORT" 2>/dev/null; then
    if [ "$MIGA80_MODE" = GRAPHICSTEST ] || [ "$MIGA80_MODE" = GRAPHICSTEST_DIRECT ]; then
      if /usr/bin/grep -q '^miga80_graphics_report=1$' \
           "$MIGA80_CANDIDATE_REPORT" &&
         /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" |
           /usr/bin/grep -Eq '^result=(pass|fail)$'; then
        break
      fi
    elif [ "$MIGA80_MODE" = INTROTEST ]; then
      if /usr/bin/grep -q '^miga80_intro_report=1$' "$MIGA80_CANDIDATE_REPORT" &&
         /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" | /usr/bin/grep -Eq '^result=(pass|fail)$'; then
        break
      fi
    elif [ "$MIGA80_MODE" = BROWSERTEST ]; then
      if /usr/bin/grep -q '^miga80_browser_report=1$' "$MIGA80_CANDIDATE_REPORT" &&
         /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" | /usr/bin/grep -Eq '^result=(pass|fail)$'; then
        break
      fi
    elif [ "$MIGA80_MODE" = CUBETEST ] || [ "$MIGA80_MODE" = CUBEPIXELTEST ] || [ "$MIGA80_MODE" = SOLIDTEST ] || [ "$MIGA80_MODE" = SOLIDPIXELTEST ]; then
      if /usr/bin/grep -q '^miga80_cube_report=1$' "$MIGA80_CANDIDATE_REPORT" &&
         /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" | /usr/bin/grep -Eq '^result=(pass|fail)$'; then
        break
      fi
    elif [ "$MIGA80_MODE" = STOPTEST ]; then
      if /usr/bin/grep -q '^miga80_stop_report=1$' \
           "$MIGA80_CANDIDATE_REPORT" &&
         /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" |
           /usr/bin/grep -Eq '^result=(pass|fail)$'; then
        break
      fi
    elif [ "$MIGA80_MODE" = SELFTEST ]; then
      if /usr/bin/grep -q '^miga80_workflow_report=1$' \
           "$MIGA80_CANDIDATE_REPORT" &&
         /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" |
           /usr/bin/grep -Eq '^result=(pass|fail)$'; then
        break
      fi
    elif [[ "$MIGA80_MODE" = AUTORUN* || "$MIGA80_MODE" = ORBYS || "$MIGA80_MODE" = CORNELL* || "$MIGA80_MODE" = LINES-* ]]; then
      if /usr/bin/grep -Eq '^(miga80_source_view_report=2|result=fail)$' \
           "$MIGA80_CANDIDATE_REPORT" &&
         /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" |
           /usr/bin/grep -Eq '^result=(pass|fail)$'; then
        break
      fi
    elif /usr/bin/tail -n 1 "$MIGA80_CANDIDATE_REPORT" |
         /usr/bin/grep -Eq '^result=(pass|fail)$'; then
      break
    fi
  fi
done

stop_emulator
MIGA80_EMULATOR_PID=""
xdfscan "$MIGA80_RUN_ADF" >/dev/null

if ! xdftool "$MIGA80_RUN_ADF" read BOOTED.TXT "$MIGA80_REPORT" \
     >/dev/null 2>&1; then
  printf 'The booted ADF did not contain BOOTED.TXT after %s seconds.\n' \
    "$MIGA80_TIMEOUT_SECONDS" >&2
  printf 'FS-UAE log: %s\n' "$MIGA80_RUN_DIR/fs-uae-output.txt" >&2
  exit 1
fi

if [[ "$MIGA80_MODE" = ORBYS || "$MIGA80_MODE" = CORNELL* || "$MIGA80_MODE" = LINES-* ]]; then
  name=$(printf '%s' "$MIGA80_MODE" | tr '[:upper:]' '[:lower:]')
  /bin/cp "$MIGA80_REPORT" "$MIGA80_OUTPUT/reports/$name-fs-uae.txt"
  python3 - "$MIGA80_REPORT" "$MIGA80_EXPECTED" "$MIGA80_MODE" <<'PY_ORBYS'
from pathlib import Path
import sys

def report(path):
    return dict(line.split("=", 1) for line in Path(path).read_text().splitlines())

amiga, host = map(report, sys.argv[1:3])
mode = sys.argv[3]
assert amiga.get("result") == "pass" and amiga.get("miga80_source_view_report") == "2", amiga
for field in ("native_execution", "runtime_stack_guards", "compiler_stack_restore"):
    assert amiga[field] == "pass", amiga
for field in ("source_bytes", "ir_instructions", "ir_blocks", "value_instructions"):
    assert amiga[field] == host[field], amiga
for field in ("encoded_bytes", "encoded_checksum"):
    assert amiga[field] == host["o1_" + field], amiga
assert amiga["runtime_fault"] == "0" and int(amiga["execution_budget_remaining"]) > 0, amiga
assert amiga["music_starts"] == "1" and amiga["music_dma_seen"] == "15", amiga
assert amiga["mouse_muted"] == amiga["mouse_restored"] == "1", amiga
fmode = int(amiga["fmode"],16)
assert fmode != 0xffff and (fmode & 3) == 3, amiga
if int(amiga["blitter_batches"]):
    always, seen = (int(amiga[key],16) for key in ("blit_dma_always","blit_dma_seen"))
    interrupts = int(amiga["blit_intena_always"],16)
    # AGA fetch, Copper, blitter and BLITHOG. The pointer is the only
    # hardware sprite on the standalone boot disk. Keep CIA-B and VBlank.
    assert (always & 0x7c0) == 0x7c0 and (interrupts & 0x6020) == 0x6020, amiga
    assert amiga["sprite_dma_paused"] == "1" and (seen & 0x20) == 0, amiga
    print(f"PASS  FMODE=${fmode:04x}, {amiga['blitter_batches']} BLITHOG batches, "
          f"DMACON always=${always:04x} seen=${seen:04x}, INTENA always=${interrupts:04x}, mouse restored")
frames, seconds = int(amiga["frames"]), int(amiga["elapsed_q16"]) / 65536
lines, conversions = int(amiga["planar_lines"]), int(amiga["c2p_calls"])
copies, discards = int(amiga["pf2_copies"]), int(amiga["pf2_discards"])
if mode.startswith("CORNELL"):
    assert frames >= 6 and 40 <= seconds < 41, amiga
    assert 1980 <= int(amiga["music_ticks"]) < 2100, amiga
    assert lines == 0 and conversions == 4, amiga
    assert copies == 0 and discards == frames - 1, amiga
    # One synchronous black frame separates the two sets of materials.
    room = int(amiga["mesh_before_palette"])
    lamp = int(amiga["mesh_batches"]) - room
    assert room >= 2 and lamp >= 2 and room + lamp == frames - 1, amiga
    assert 20 <= int(amiga["mesh_palette_q16"]) / 65536 < 21, amiga
    assert int(amiga["mesh_draws"]) == room + 6 * lamp, amiga
    assert int(amiga["mesh_vertices"]) == 44 * room + 90 * lamp, amiga
    # The transition also clears the four PF1 planes that held the first caption.
    assert int(amiga["blitter_batches"]) == frames + 1, amiga
    early, ahead = int(amiga["mesh_early"]), int(amiga["mesh_ahead"])
    assert early == (frames - 2 if mode == "CORNELL" else 0), amiga
    assert (0 < ahead <= frames - 4 if early else ahead == 0), amiga
    print(f"PASS  {ahead} preparations started before display acknowledgement, "
          f"{room} room and {lamp} lamp batches, four PF1 conversions")
elif mode == "ORBYS":
    # Only the mountain background and its replacement need both bitmaps.
    assert copies == 2 and discards > 0, amiga
    assert 3000 <= int(amiga["music_ticks"]) < 3120, amiga
    assert frames >= 8 and 60.7 <= seconds < 62, amiga
    assert lines > 112 and 0 < conversions < frames and int(amiga["blitter_batches"]) > 0, amiga
    balls = int(amiga["object_frames"])
    span = int(amiga["object_span_q16"]) / 65536
    assert balls > 1 and int(amiga["object_count"]) == 64 * balls, amiga
    assert int(amiga["object_c2p_calls"]) == 0 and span > 0, amiga
    print(f"PASS  {balls} frames of 64 masked BOBs, no C2P, "
          f"{(balls-1)/span:.2f} fps between first and last presentation")
else:
    assert frames >= 2 and 12 <= seconds < 13, amiga
    assert 590 <= int(amiga["music_ticks"]) < 665, amiga
    if mode == "LINES-PLANAR":
        assert lines == 52 * frames and conversions == 0, amiga
        assert copies == 0 and discards == frames - 1, amiga
    else:
        assert lines == 0 and conversions == frames, amiga
        assert copies == discards == 0, amiga
print(f"PASS  PF2 preservation copies={copies}, full clears superseding a copy={discards}")
print(f"PASS  {mode}, matching 68020 code, four Paula channels, {frames} frames "
      f"in {seconds:.2f} s ({frames/seconds:.2f} fps)")
PY_ORBYS
  exit 0
fi

if [ "$MIGA80_MODE" = CUBETEST ] || [ "$MIGA80_MODE" = CUBEPIXELTEST ] || [ "$MIGA80_MODE" = SOLIDTEST ] || [ "$MIGA80_MODE" = SOLIDPIXELTEST ]; then
  if [ "$MIGA80_MODE" = SOLIDTEST ] || [ "$MIGA80_MODE" = SOLIDPIXELTEST ]; then
    /bin/cp "$MIGA80_REPORT" "$MIGA80_OUTPUT/reports/$MIGA80_MODE-fs-uae.txt"
  elif [ "$MIGA80_MODE" = CUBEPIXELTEST ]; then
    /bin/cp "$MIGA80_REPORT" "$MIGA80_OUTPUT/reports/cube-chunky-fs-uae.txt"
    /bin/cp "$MIGA80_REPORT" "$MIGA80_OUTPUT/reports/cube-chunky-$MIGA80_C2P_REPORT_NAME-fs-uae.txt"
  else
    /bin/cp "$MIGA80_REPORT" "$MIGA80_OUTPUT/reports/cube-fs-uae.txt"
  fi
  python3 - "$MIGA80_REPORT" "$MIGA80_C2P_EXPECTED" "$MIGA80_MODE" "$MIGA80_SOURCE_ADF" "$MIGA80_FAST_MEMORY" "$MIGA80_C2P_REPORT_NAME" <<'PY_CHECK'
import hashlib, json, pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
values = dict(line.split('=', 1) for line in s.splitlines())
assert int(values.get('frames', '0')) >= 2, s
pixel = sys.argv[3] in ('CUBEPIXELTEST', 'SOLIDPIXELTEST')
assert int(values["pf2_copies"]) == 0, s
assert int(values["pf2_discards"]) == (0 if pixel else int(values["frames"]) - 1), s
print(f"PASS  {values['frames']} frames, zero PF2 copies, {values['pf2_discards']} superseded copies")
assert 10 * 65536 <= int(values.get('elapsed_q16', '0')) < 11 * 65536, s
if sys.argv[3] == 'SOLIDTEST':
    count = int(values['frames'])
    assert int(values['xor_batches']) == count and int(values['masked_words']) == 0, s
    before = int(values['xor_mask_words']) * 30 / (1024 * count)
    after = int(values['xor_words']) * 16 / (1024 * count)
    assert 0 < after <= 64 and after < before, s
    print(f"PASS  {count * 65536 / int(values['elapsed_q16']):.2f} fps, "
          f"4 XOR fills/frame, face DMA payload {after:.2f} KiB/frame "
          f"({before:.2f} with masks for the same poses)")
    hz = int(values['xor_hz'])
    assert hz > 0, s
    ms = [int(values[f'xor_{name}_ticks']) * 1000 / (hz * count)
          for name in ('prepare', 'seed', 'fill')]
    assert min(ms) > 0, s
    print(f"PASS  mean {sum(ms):.2f} ms/frame, clear + spans {ms[0]:.2f}, "
          f"seeds {ms[1]:.2f}, four fills {ms[2]:.2f}")
if sys.argv[3] in ('SOLIDTEST', 'SOLIDPIXELTEST'):
    assert 490 <= int(values['music_ticks']) <= 550, s
    assert 80 <= int(values['music_position']) <= 92, s
    assert int(values['music_starts']) == 1 and int(values['music_dma_seen']) == 15, s
if sys.argv[3] in ('CUBEPIXELTEST', 'SOLIDPIXELTEST'):
    assert values['c2p_backend'] == sys.argv[2].lower(), s
    for sample in range(2):
        v = {k.removeprefix(f'sample{sample}_'): int(n) for k, n in values.items()
             if k.startswith(f'sample{sample}_')}
        assert v['frames'] == v['c2p_calls'] >= 2, s
        assert 10 * 65536 <= v['elapsed_q16'] < 11 * 65536, s
        assert v['eclock_hz'] > 0, s
        assert 0 < v['c2p_min_ticks'] <= v['c2p_max_ticks'], s
        assert v['c2p_min_ticks'] * v['c2p_calls'] <= v['c2p_ticks'] <= v['c2p_max_ticks'] * v['c2p_calls'], s
        print(f"{values['c2p_backend']} sample {sample}: {v['frames']} frames, "
              f"{v['elapsed_q16']/65536:.4f} s, C2P mean "
              f"{1000*v['c2p_ticks']/v['c2p_calls']/v['eclock_hz']:.3f} ms")
    metadata_name = (f'cube-chunky-{sys.argv[6]}-fs-uae.json'
                     if sys.argv[3] == 'CUBEPIXELTEST' else f'{sys.argv[3]}-fs-uae.json')
    p.with_name(metadata_name).write_text(json.dumps({
        'adf_sha256': hashlib.sha256(pathlib.Path(sys.argv[4]).read_bytes()).hexdigest(),
        'fast_kib': int(sys.argv[5]), 'chip_kib': 2048, 'accuracy': 1, 'model': 'A1200 PAL'
    }, indent=2) + '\n')
p.write_text(''.join(line + '\n' for line in s.splitlines()
                     if not line.startswith(('frames=', 'pf2_copies=', 'pf2_discards=', 'elapsed_q16=',
                                             'xor_', 'masked_words=', 'c2p_backend=', 'sample0_', 'sample1_', 'music_'))))
PY_CHECK
fi
if ! /usr/bin/diff -u "$MIGA80_EXPECTED" "$MIGA80_REPORT"; then
  printf 'The source-view ADF report did not match the expected result.\n' >&2
  exit 1
fi

printf 'PASS  standalone MIGA-80 ADF booted and opened the source view\n'
printf 'PASS  AGA readback matches the canonical 4x8 source framebuffer\n'
if [ "$MIGA80_MODE" = AUTORUN ]; then
  /bin/cp "$MIGA80_REPORT" \
    "$MIGA80_OUTPUT/reports/source-view-adf-autorun-fs-uae.txt"
  printf 'PASS  on-target source compilation and native execution completed\n'
fi

if [ "$MIGA80_MODE" = AUTORUN_DIRECT ]; then
  /bin/cp "$MIGA80_REPORT" \
    "$MIGA80_OUTPUT/reports/source-view-adf-direct-fs-uae.txt"
  printf 'PASS  native execution with NOSUPERVISOR completed\n'
fi

if [ "$MIGA80_MODE" = SELFTEST ]; then
  /bin/cp "$MIGA80_REPORT" \
    "$MIGA80_OUTPUT/reports/source-view-adf-workflow-fs-uae.txt"
  printf 'PASS  repeated compile/run/fault/source cycles and cleanup completed\n'
fi

if [ "$MIGA80_MODE" = STOPTEST ]; then
  /bin/cp "$MIGA80_REPORT" \
    "$MIGA80_OUTPUT/reports/source-view-adf-stop-fs-uae.txt"
  printf 'PASS  input.device Escape stopped guarded, unguarded, and stalled code\n'
fi

if [ "$MIGA80_MODE" = GRAPHICSTEST ] || [ "$MIGA80_MODE" = GRAPHICSTEST_DIRECT ]; then
  if [ "$MIGA80_MODE" = GRAPHICSTEST ]; then
    MIGA80_GRAPHICS_REPORT=source-view-adf-graphics-fs-uae.txt
  else
    MIGA80_GRAPHICS_REPORT=source-view-adf-graphics-direct-fs-uae.txt
  fi
  /bin/cp "$MIGA80_REPORT" \
    "$MIGA80_OUTPUT/reports/$MIGA80_GRAPHICS_REPORT"
  printf 'PASS  masked OBJECTS, PLANAR blitter and PIXEL CPU match the host reference on both playfields\n'
fi

if [ "$MIGA80_MODE" = BROWSERTEST ]; then
  /bin/cp "$MIGA80_REPORT" \
    "$MIGA80_OUTPUT/reports/release-browser-fs-uae.txt"
  printf 'PASS  SYS: browser, mouse/keyboard loading, errors, execution and cleanup\n'
fi

if [ "$MIGA80_MODE" = INTROTEST ]; then
  /bin/cp "$MIGA80_REPORT" \
    "$MIGA80_OUTPUT/reports/release-intro-fs-uae.txt"
  printf 'PASS  logo intro, generated PCM on Paula, Escape, palette and resource cleanup\n'
fi
