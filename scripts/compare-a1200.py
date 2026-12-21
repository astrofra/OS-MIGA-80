#!/usr/bin/env python3
"""Boot the same PAL benchmark disk with Chip RAM alone and with Fast RAM."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import subprocess

SMOKE = Path("tests/smoke/source-view-adf")
CASES = {
    "cornell-sync": ("CORNELL-SYNC", "cornell-sync"),
    "cornell": ("CORNELL", "cornell"),
    "orbys": ("ORBYS", "orbys"),
    "overlap": ("ORBYS", "orbys"),
    "graphics": ("GRAPHICSTEST", "graphics"),
    "wire": ("CUBETEST", "cube"),
    "solid": ("SOLIDTEST", "solid"),
    "wire-pixel": ("CUBEPIXELTEST", "cube-chunky"),
    "solid-pixel": ("SOLIDPIXELTEST", "cube-chunky"),
    "lines-planar": ("LINES-PLANAR", "lines-planar"),
    "lines-pixel": ("LINES-PIXEL", "lines-pixel"),
}


def prepare(name, encoder, root):
    if name.startswith("cornell"):
        source = Path("assets/demo/cornell.lua")
        if name == "cornell-sync":
            text = source.read_text()
            assert text.count("flip3()") == 2
            source = root / (name + ".lua")
            source.write_text(text.replace("flip3()", "flip()"))
    elif name == "orbys":
        source = Path("assets/demo/orbys.lua")
    elif name.startswith("lines-"):
        source = root / (name + ".lua")
        template = Path("tests/benchmark/orbys/lines.lua.in").read_text()
        source.write_text(template.replace("@LAYER@", name[6:].upper()))
    else:
        return SMOKE / (name + "-expected.txt")
    oracle = root / (name + ".txt")
    with oracle.open("w") as out:
        subprocess.run([encoder, "--guarded", source, oracle.with_suffix(".bin"),
                        oracle.with_suffix(".s")], stdout=out, check=True)
    return oracle


def measure(scene, fast, disk, expected, root):
    mode, _ = CASES[scene]
    out = root / scene / f"fast-{fast}"
    out.mkdir(parents=True, exist_ok=True)
    schedule = {"orbys": "serial", "overlap": "overlap"}.get(scene, "")
    env = dict(os.environ, LC_ALL="C", MIGA80_FS_UAE_OUTPUT=str(out.resolve()),
               MIGA80_FS_UAE_FAST_MEMORY=str(fast), MIGA80_BENCH_DISK="1",
               MIGA80_OBJECT_SCHEDULE=schedule, MIGA80_C2P_BACKEND="DEFAULT")
    env.setdefault("MIGA80_FS_UAE_TIMEOUT_SECONDS", "360")
    log = out / "run.log"
    print(f"Booting {scene} with {fast} KiB Fast", flush=True)
    with log.open("w") as stream:
        result = subprocess.run(["scripts/test-miga80-demo-adf-fs-uae.sh", disk, expected, mode],
                                env=env, stdout=stream, stderr=subprocess.STDOUT)
    if result.returncode:
        raise RuntimeError(f"{scene} with {fast} KiB Fast failed. See {log}")
    if mode == "GRAPHICSTEST":
        raw = out / "reports" / "source-view-adf-graphics-fs-uae.txt"
        print(f"PASS  overlap readback with {fast} KiB Fast", flush=True)
        return dict(fast_kib=fast, report=str(raw), readback="pass")
    report = {"CUBETEST": "cube", "CUBEPIXELTEST": "cube-chunky"}.get(mode, mode)
    if mode.startswith(("LINES-", "ORBYS", "CORNELL")):
        report = mode.lower()
    raw = out / "reports" / (report + "-fs-uae.txt")
    v = dict(line.split("=", 1) for line in raw.read_text().splitlines())
    fps = int(v["frames"]) * 65536 / int(v["elapsed_q16"])
    data = dict(fast_kib=fast, report=str(raw), frames=int(v["frames"]),
                elapsed_q16=int(v["elapsed_q16"]), fps=fps)
    if mode.startswith("CORNELL"):
        if int(v["mesh_mem"]) != (4 if fast else 2):
            raise RuntimeError(f"Unexpected geometry memory in {raw}")
        room = int(v["mesh_before_palette"])
        lamp = int(v["mesh_batches"]) - room
        split = int(v["mesh_palette_q16"])
        data.update(early=int(v["mesh_early"]), ahead=int(v["mesh_ahead"]),
                    batches=int(v["mesh_batches"]), code=v["encoded_checksum"],
                    room_frames=room, lamp_frames=lamp,
                    room_fps=room * 65536 / split,
                    lamp_fps=lamp * 65536 / (int(v["elapsed_q16"]) - split))
    if mode == "ORBYS":
        # Exec TypeOfMem returns MEMF_CHIP=2 or MEMF_FAST=4 after masking.
        for key in ("code_mem", "stack_mem", "sheet_mem", "cache_mem", "bitmap_mem"):
            want = 4 if fast and key in ("code_mem", "stack_mem", "sheet_mem") else 2
            if int(v[key]) != want:
                raise RuntimeError(f"{raw} has {key}={v[key]}, expected {want}")
        frames, early = int(v["object_frames"]), int(v["object_early"])
        if (v["supervision"] != "exec-task" or int(v["object_confirmed"]) != frames
                or early != (frames - 2 if schedule == "overlap" else 0)):
            raise RuntimeError(f"Object submission mismatch in {raw}")
        data.update(object_fps=(frames - 1) * 65536 / int(v["object_span_q16"]),
                    object_frames=frames, early=early, code=v["encoded_checksum"])
    print(f"PASS  {scene} with {fast} KiB Fast, {fps:.2f} fps", flush=True)
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disk", type=Path)
    parser.add_argument("encoder", type=Path)
    parser.add_argument("--fast-kib", type=int, default=4096)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--scenes", nargs="+", choices=CASES, default=list(CASES))
    args = parser.parse_args()
    if args.fast_kib <= 0 or args.jobs <= 0:
        parser.error("--fast-kib and --jobs must be positive")
    root = args.disk.parent
    scenes = list(dict.fromkeys(args.scenes))
    expected = {key: prepare(key, args.encoder, root) for key in dict.fromkeys(
        CASES[scene][1] for scene in scenes)}
    digest = hashlib.sha256(args.disk.read_bytes()).hexdigest()
    result = dict(adf_sha256=digest, model="PAL A1200", chip_kib=2048, accuracy=1, runs={})
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = {scene: [pool.submit(measure, scene, fast, args.disk, expected[CASES[scene][1]], root)
                           for fast in (0, args.fast_kib)] for scene in scenes}
        for scene in scenes:
            result["runs"][scene] = [f.result() for f in futures[scene]]
    if hashlib.sha256(args.disk.read_bytes()).hexdigest() != digest:
        raise RuntimeError("The benchmark disk changed during the comparison")
    print(f"{'Frames/s':20} {'Chip only':>10} {f'+{args.fast_kib} KiB':>12}")
    for scene, pair in result["runs"].items():
        if "readback" in pair[0]:
            print(f"{scene:20} {'pass':>10} {'pass':>12}")
            continue
        print(f"{scene:20} {pair[0]['fps']:10.2f} {pair[1]['fps']:12.2f}")
        if "room_fps" in pair[0]:
            print(f"  {'Cornell Box':18} {pair[0]['room_fps']:10.2f} {pair[1]['room_fps']:12.2f}")
            print(f"  {'After Hours':18} {pair[0]['lamp_fps']:10.2f} {pair[1]['lamp_fps']:12.2f}")
        if "object_fps" in pair[0]:
            print(f"  {'64 balls':18} {pair[0]['object_fps']:10.2f} {pair[1]['object_fps']:12.2f}")
    output = root / "comparison.json"
    output.write_text(json.dumps(result, indent=2) + "\n")
    print(output)


if __name__ == "__main__":
    main()
