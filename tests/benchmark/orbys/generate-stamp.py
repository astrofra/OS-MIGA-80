"""Emit a 68020 chunky stamp for the 15 x 15 blue sphere in orbys.lua."""

print(".text\n.even\n.globl _orbys_stamp\n_orbys_stamp:\n movea.l 4(%sp),%a0")
for y in range(-7, 8):
    half = 7 - y*y // 9
    row = bytearray([max(2, 1-y)] * (2*half + 1))
    if y == -4:
        row[half-4:half+2] = bytes([9]) * 6
    if y == 5:
        row[half-3:half+5] = bytes([7]) * 8
    offset = y*256 - half
    # The 68020 accepts unaligned stores. Leave transparent pixels untouched.
    for size, suffix in ((4, "l"), (2, "w"), (1, "b")):
        while len(row) >= size:
            print(f" move.{suffix} #0x{row[:size].hex()},{offset}(%a0)")
            del row[:size]
            offset += size
print(" rts")
