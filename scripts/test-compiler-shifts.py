#!/usr/bin/env python3
"""Exercise O1 constant divisors with the real 68020 encoders and Musashi."""
from pathlib import Path
import subprocess
import sys


def run(*args):
    subprocess.run(args, stdout=subprocess.DEVNULL, check=True)


def main(encoder, compiler, runner, assembler, objcopy, directory):
    out = Path(directory)
    out.mkdir(parents=True, exist_ok=True)

    def build(name, source, guarded=True):
        src, asm, raw, obj, gnu = (out / (name + suffix)
                                    for suffix in ('.lua', '.s', '.bin', '.o', '-gnu.bin'))
        src.write_text(source + '\n')
        if guarded:
            run(encoder, '--guarded', src, raw, asm)
        else:
            run(encoder, '--o1', src, raw)
            run(compiler, src, '-O1', '-S', '-o', asm)
        run(assembler, '-m68020', asm, '-o', obj)
        run(objcopy, '-O', 'binary', '-j', '.text', obj, gnu)
        return raw, gnu, asm.read_text()

    def check(binary, x, expected):
        run(runner, '--case', binary, binary.stem, hex(x & 0xffffffff), '0', '0',
            hex(expected & 0xffffffff))

    count = 0
    for kind, divisors in (
            ('i32', (2, 4, -8, 16, 256, 512, 65536, 1 << 30, -(1 << 31))),
            ('i8', (2, -4, -128)), ('i16', (16, -256, -32768)),
            ('u8', (2, 128)), ('u16', (4, 256, 32768)),
            ('fix', (2.0, -4.0, 0.5, -0.25, 1 / 65536, -32768.0))):
        width = 32 if kind == 'fix' else int(kind[1:])
        limit = 1 << (width - (not kind.startswith('u')))
        lowest = 0 if kind.startswith('u') else -limit
        for index, divisor in enumerate(divisors):
            scale = 65536 if kind == 'fix' else 1
            literal = f'{divisor:.9f}'.rstrip('0') if scale > 1 else str(divisor)
            if literal.endswith('.'):
                literal += '0'
            if divisor == -(1 << 31):
                literal = '(-2147483647-1)'
            if kind == 'fix' and divisor == -32768:
                literal = '(-32767.0-1.0)'
            source = f'function q(x:{kind}):{kind} local y:{kind}=x y /= {literal} return y end'
            raw, gnu, asm = build(f'{kind}-{index}', source, guarded=index % 2 == 0)
            assert raw.read_bytes() == gnu.read_bytes(), asm
            assert 'divs.l' not in asm and 'divu.l' not in asm and 'divul.l' not in asm, asm
            if kind.startswith('u') or abs(divisor) < 1:
                assert 'bpl' not in asm and ('lsr.l' in asm or 'lsl.l' in asm), asm
            else:
                assert 'bpl.s' in asm and 'asr.l' in asm, asm
            denom = int(divisor * scale)
            for x in (lowest, lowest + 1, -257, -17, -3, -1, 0, 1, 3, 17, 257, limit - 1):
                if lowest <= x < limit:
                    result = abs(x) * scale // abs(denom)
                    check(raw, x, -result if (x < 0) != (denom < 0) else result)
                    count += 1

    # Check live operands, spilled temporaries and the sign flags set by MOVE.
    raw, gnu, asm = build('reuse', 'function q(x:i32):i32 return x/16+x end')
    assert raw.read_bytes() == gnu.read_bytes() and 'bpl.s' in asm and 'tst.l' not in asm
    check(raw, -35, -37)
    raw, gnu, asm = build('other', 'function q(x:i32):i32 return x/6 end')
    assert raw.read_bytes() == gnu.read_bytes() and 'divs.l' in asm
    check(raw, -35, -5)
    raw, gnu, asm = build('spill', 'function q(x:i32):i32 ' +
        ' '.join(f'local a{i}:i32=x/{1 << i}' for i in range(1, 11)) +
        ' return ' + '+'.join(f'a{i}' for i in range(1, 11)) + ' end')
    assert '(%a6)' in asm and 'divs.l' not in asm
    for image in (raw, gnu):
        check(image, -2047, -sum(2047 >> i for i in range(1, 11)))

    # A bounded i32 counter is safe. Other loops retain signed rounding.
    for name, kind, start, stop, step, bias in (
            ('counter', 'i32', '0', 6, 1, False),
            ('negative', 'i32', '-3', 6, 1, True),
            ('unknown', 'i32', 'x', 6, 1, True),
            ('stride', 'i32', '0', 6, 2, True),
            ('narrow', 'i8', '-3', 6, 1, True)):
        src = (f'function q(x:{kind}):{kind} local i:{kind}={start} local y:{kind}=0 '
               f'while i<{stop} do y=y+i/2 i=i+{step} end return y end')
        raw, gnu, asm = build(name, src, guarded=False)
        assert ('asr.l' in asm if bias else 'lsr.l' in asm and 'bpl.s' not in asm), asm
        initial = -3 if start == 'x' else int(start)
        for image in (raw, gnu):
            check(image, -3, sum(int(i / 2) for i in range(initial, stop, step)))

    # The counter fits the bound field, but i*i can wrap to a negative i32.
    for start, bias in ((3, False), (65533, True)):
        src = (f'function q(x:i32):i32 local i:i32={start} local y:i32=0 '
               f'while i<{start+1} do y=i*i/2 i=i+1 end return y end')
        raw, gnu, asm = build(f'square-{start}', src, guarded=False)
        assert ('asr.l' in asm if bias else 'lsr.l' in asm and 'bpl.s' not in asm), asm
        square = (start * start + 2**31) % 2**32 - 2**31
        for image in (raw, gnu):
            check(image, 0, int(square / 2))

    # The original hot loops must actually use one shift per quotient.
    for name, expected in (('cube-solid', 7), ('orbys', 4)):
        _, _, asm = build(name, Path(f'assets/demo/{name}.lua').read_text())
        shifts = [line for line in asm.splitlines() if 'lsr.l' in line and '#8,' not in line]
        assert len(shifts) == expected, (name, shifts)
    print(f'PASS  {count} power-of-two quotients, signed rounding, Q16.16 wrap, spills and loop bounds')


if __name__ == '__main__':
    main(*sys.argv[1:])
