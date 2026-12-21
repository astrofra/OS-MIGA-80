#!/usr/bin/env python3
"""Exercise graphics calls with hostile callee registers and generate AGA oracles."""
import json
import pathlib
import subprocess
import sys


def run(*args, **kwargs):
    return subprocess.run(args, check=True, text=True, **kwargs)


def check_fixture(host, runner, cc, assembler, objcopy, root, name):
    out = root / ('build/host/drawing' if name == 'layers' else 'build/host/drawing/sprites')
    out.mkdir(parents=True, exist_ok=True)
    fixture = root / f'tests/runtime/{name}.lua'
    handlers = ((4, 3), (36, 1), (40, 3), (44, 2), (64, 1), (68, 0), (72, 2), (76, 2),
                (104, 3), (108, 1), (112, 2), (116, 3), (120, 2), (124, 2),
                (128, 2), (132, 2), (136, 3))
    report = run(host, str(fixture), str(out), capture_output=True).stdout
    values = dict(line.split('=') for line in report.splitlines())
    print(report, end='', flush=True)
    wrapper = ['.text', '.even', 'entry:']
    for offset, count in handlers:
        wrapper += [f' lea handler{offset}(%pc),%a0', f' move.l %a0,{offset}(%a5)']
    wrapper += [' move.l #1000000,12(%a5)', ' move.l #0x811c9dc5,144(%a5)',
                ' bsr generated', ' move.l 144(%a5),%d0', ' rts']
    for offset, count in handlers:
        wrapper += [f'handler{offset}:', ' movem.l %d0-%d2,-(%sp)',
                    ' move.l 144(%a5),%d0', ' rol.l #5,%d0', f' eori.l #{offset},%d0']
        for arg in range(count):
            wrapper += [' rol.l #5,%d0', f' move.l {arg*4}(%sp),%d1', ' eor.l %d1,%d0']
        wrapper += [' move.l %d0,144(%a5)', ' lea 12(%sp),%sp',
                    (' moveq #9,%d0' if offset == 112 else ' move.l #0xdead0000,%d0'), ' move.l #0xdead0001,%d1',
                    ' move.l #0xdead0002,%d2', ' movea.l #0xdead0003,%a0',
                    ' movea.l #0xdead0004,%a1', ' rts']
    wrapper += ['.balign 4', 'generated:', ' .incbin CODE_FILE']
    source = out / 'entry.S'
    source.write_text('\n'.join(wrapper)+'\n')
    for mode in range(3):
        native = out / f'mode{mode}.bin'
        obj = out / f'mode{mode}.o'
        binary = out / f'mode{mode}-assembly.bin'
        run(assembler, '-m68020', str(out / f'mode{mode}.s'), '-o', str(obj))
        run(objcopy, '-O', 'binary', '-j', '.text', str(obj), str(binary))
        # GNU appends the single length-prefixed glyph to .text. The direct
        # encoder resolves the same resource ID through the owner's AST pool.
        pool = b'\x00\x00\x00\x01A\x00\x00\x00' if name == 'sprites' else b''
        # O0 textual emission omits fallthrough jumps; its direct encoder does not.
        if mode != 0 and native.read_bytes() + pool != binary.read_bytes():
            raise RuntimeError(f'mode {mode}: native/GNU bytes differ')
        for variant, code in (('direct', native), ('gnu', binary)):
            image = out / f'mode{mode}-{variant}-runtime.bin'
            run(cc, '-c', '-m68020', f'-DCODE_FILE="{code}"', str(source), '-o', str(obj))
            run(objcopy, '-O', 'binary', '-j', '.text', str(obj), str(image))
            run(runner, '--pset-case', str(image), f'{name}-mode{mode}-{variant}', '0', '0', '0',
                '0x'+values['trace'], '0')
    return values, '\n'.join(json.dumps(line) for line in fixture.read_text().splitlines(True))


def main():
    root = pathlib.Path(__file__).resolve().parent.parent
    values, source = check_fixture(*sys.argv[1:], root, 'layers')
    sprites, sprite_source = check_fixture(*sys.argv[1:], root, 'sprites')
    header = root / 'build/generated/drawing_test_data.h'
    header.parent.mkdir(parents=True, exist_ok=True)
    header.write_text('/* Generated from tests/runtime by test-drawing.py. */\n' +
                      '#define DRAW_TEST_PIXEL UINT32_C(0x'+values['pixel']+')\n' +
                      '#define DRAW_TEST_PLANAR UINT32_C(0x'+values['planar']+')\n' +
                      '#define DRAW_TEST_LINES '+values['planar_lines']+'U\n' +
                      '#define DRAW_SPRITE_PIXEL UINT32_C(0x'+sprites['pixel']+')\n' +
                      '#define DRAW_SPRITE_PLANAR UINT32_C(0x'+sprites['planar']+')\n' +
                      '#define DRAW_SPRITE_LINES '+sprites['planar_lines']+'U\n' +
                      'static const char draw_test_source[] =\n'+source+';\n' +
                      'static const char draw_sprite_source[] =\n'+sprite_source+';\n')
    print('PASS  CPU pixels, masked BOBs, clipping, O0/O1/guarded graphics ABI and call order', flush=True)


if __name__ == '__main__':
    main()
