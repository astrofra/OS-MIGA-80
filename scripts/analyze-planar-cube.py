#!/usr/bin/env python3
"""Replay the solid-cube oracle and estimate PF2 payloads for the 3D roadmap."""

import argparse
from itertools import groupby
from pathlib import Path


def triangle_spans(coords):
    """Intersect at pixel centers with the half-open rule in graphics/triangle.c."""
    points = list(zip(coords[::2], coords[1::2]))
    cuts = {}
    for a, b in zip(points, points[1:] + points[:1]):
        (x0, y0), (x1, y1) = sorted((a, b), key=lambda p: p[1])
        dx, dy = x1 - x0, y1 - y0
        for y in range(y0, y1):
            # ceil(x(y + 1/2) - 1/2), using floor division on the negation.
            x = x0 - (dy - dx * (2 * (y - y0) + 1)) // (2 * dy)
            cuts.setdefault(y, []).append(x)
    return [(y, min(xs), max(xs)) for y, xs in cuts.items() if min(xs) < max(xs)]


def rectangle_words(spans):
    """Include the left-1 boundary seed and round out to whole 16-bit words."""
    if not spans:
        return 0
    rows, left, right = zip(*spans)
    first = max(0, min(left) - 1) // 16
    last = (max(right) - 1) // 16
    return (last - first + 1) * (max(rows) - min(rows) + 1)


def fill_row(spans, resolve):
    """Model four simultaneous exclusive fills with one four-bit color per pixel."""
    seeds = bytearray(256)
    if resolve:
        events = []
        for order, (left, right, color) in enumerate(spans):
            events.extend(((left, order, color), (right, order, None)))
        active = {}
        previous = 0
        for x, changes in groupby(sorted(events), key=lambda event: event[0]):
            for _, order, color in changes:
                if color is None:
                    del active[order]
                else:
                    active[order] = color
            current = active[max(active)] if active else 0
            if x:
                seeds[x - 1] = previous ^ current
            previous = current
    else:
        for left, right, color in spans:
            if left:
                seeds[left - 1] ^= color
            seeds[right - 1] ^= color
    # The rightmost carry starts at zero on every row.
    for x in range(254, -1, -1):
        seeds[x] ^= seeds[x + 1]
    return seeds


def analyze(directory):
    frames = (directory / "frames.bin").read_bytes()
    if len(frames) != 250 * 65536:
        raise ValueError("Expected 250 full frames from gmake solid-cube-test")
    trace = [[] for _ in range(250)]
    for line in (directory / "edges.txt").read_text().splitlines():
        number, *coords, color = map(int, line.split())
        if not (0 <= number < 250 and len(coords) == 6 and 0 <= color < 16
                and all(0 <= v < 256 for v in coords)):
            raise ValueError(f"Unexpected cube trace row {line}")
        trace[number].append((coords, color))

    triangles = faces = nonempty = 0
    triangle_words = face_words = frame_words = 0
    errors = {}
    for number, commands in enumerate(trace):
        if not commands or len(commands) % 2:
            raise ValueError(f"Expected pairs of triangles in frame {number}")
        rows = [[] for _ in range(256)]
        bounds = []
        for i in range(0, len(commands), 2):
            (a, ink), (b, other) = commands[i:i + 2]
            if ink != other or a[:2] + a[4:] != b[:4]:
                raise ValueError(f"Unexpected face diagonal in frame {number}")
            pair = []
            for coords in (a, b):
                spans = triangle_spans(coords)
                triangles += 1
                nonempty += bool(spans)
                triangle_words += rectangle_words(spans)
                pair.extend(spans)
                for y, left, right in spans:
                    rows[y].append((left, right, ink))
            faces += 1
            face_words += rectangle_words(pair)
            bounds.extend(pair)
        frame_words += rectangle_words(bounds)
        for y, spans in enumerate(rows):
            start = number * 65536 + y * 256
            expected = frames[start:start + 256]
            if fill_row(spans, True) != expected:
                raise ValueError(f"Resolved fill differs in frame {number}, row {y}")
            raw = fill_row(spans, False)
            if raw != expected:
                errors[number] = errors.get(number, 0) + sum(a != b for a, b in zip(raw, expected))

    print(f"{len(trace)} frames, {faces} faces, {triangles} triangles, {nonempty} nonempty")
    print("Mean blitter payload per frame, excluding PF2 clear and CPU seed writes")
    # Mask clear D, fill AD, four ACD composites. Direct fill uses four AD passes.
    for name, words, transfers in (("triangles", triangle_words, 15),
                                   ("paired bounds", face_words, 15),
                                   ("resolved fill", frame_words, 8)):
        print(f"{name:16} {words:8} rectangle words total, "
              f"{words * transfers * 2 / len(trace) / 1024:6.2f} KiB/frame")
    print(f"Raw XOR mismatched pixels by frame {errors}")
    print("PASS  Resolved spans reproduce every reference pixel")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", nargs="?", type=Path, default=Path("build/host/solid-cube"))
    analyze(parser.parse_args().directory)
