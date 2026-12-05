#!/usr/bin/env python3
"""Test, build and verify a native 3DS release; never pushes or modifies tags."""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import zipfile

from atlas_paths import validate as validate_atlases

NATIVE = Path(__file__).resolve().parents[1]
ROOT = NATIVE.parent
TITLE_ID = 0x000400000D013E00
PROBE_MARKERS = (b'/autoplay', b'quads_peak', b'Stairs %.1f', b'%s %.0f %.0f cell%d,%d',
                 b'Pezo %.1f', b'eye-0.bgr', b'performance-v54-before.csv', b'performance-v54-after.csv')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_artifacts(directory, title_version, romfs=NATIVE / 'romfs'):
    """Check actual CIA headers and embedded metadata/data, not process status."""
    data = (directory / 'doi3ds.3dsx').read_bytes()
    cia = (directory / 'doi3ds.cia').read_bytes()
    smdh = (directory / 'doi3ds.smdh').read_bytes()
    require(data[:4] == b'3DSX' and len(data) >= 44, 'Missing 3DSX header')
    offset = struct.unpack_from('<I', data, 40)[0]
    require(0 < offset < len(data), '3DSX has no embedded RomFS')
    require(len(smdh) == 0x36C0 and smdh[:4] == b'SMDH', 'Invalid SMDH')
    require(struct.unpack_from('<I', smdh, 0x2028)[0] == 0x145, 'Unexpected SMDH flags')
    icon_offset, icon_size = struct.unpack_from('<II', data, 32)
    require(icon_size == len(smdh) and data[icon_offset:icon_offset + icon_size] == smdh,
            '3DSX icon metadata does not reference the expected SMDH')
    for marker in PROBE_MARKERS:
        require(marker not in data and marker not in cia, f'Diagnostic marker in package: {marker!r}')
    require(all((romfs / name).is_file() for name in ('roomtpl.bin', 'dungeons.bin')),
            'Source RomFS is missing its dungeon/template data')
    for path in sorted(romfs.rglob('*')):
        if not path.is_file() or path.name == '.DS_Store':
            continue
        content = path.read_bytes()
        require(data.find(content, offset) >= offset and content in cia, f'RomFS mismatch: {path.relative_to(romfs)}')
    require(len(cia) >= 32, 'CIA is truncated')
    header, _, _, cert, ticket, tmd, _, _ = struct.unpack_from('<IHHIIIIQ', cia)
    aligned = lambda value: (value + 63) & ~63
    tmd_start = aligned(aligned(aligned(header) + cert) + ticket)
    ncch = aligned(tmd_start + tmd)
    require(ncch + 0x220 <= len(cia), 'CIA content header is truncated')
    require(int.from_bytes(cia[tmd_start + 0x1DC:tmd_start + 0x1DE], 'big') == title_version,
            'CIA title version does not match the requested update')
    require(cia[ncch + 0x100:ncch + 0x104] == b'NCCH', 'CIA contains no unencrypted NCCH header')
    require(int.from_bytes(cia[ncch + 0x118:ncch + 0x120], 'little') == TITLE_ID, 'Title ID changed')
    require(struct.unpack_from('<I', cia, ncch + 0x200 + 0x1C)[0] == 0x40000, 'Startup stack setting changed')
    exefs = ncch + struct.unpack_from('<I', cia, ncch + 0x1A0)[0] * 512
    require(exefs > ncch and exefs + 512 <= len(cia), 'ExeFS header is missing')
    icons = []
    for index in range(10):
        entry = exefs + index * 16
        if cia[entry:entry + 8].rstrip(b'\0') == b'icon':
            start, length = struct.unpack_from('<II', cia, entry + 8)
            icons.append(cia[exefs + 512 + start:exefs + 512 + start + length])
    require(icons == [smdh], 'CIA ExeFS icon differs from the verified SMDH')
    return {'title_id': f'{TITLE_ID:016X}', 'title_version': title_version, 'smdh_flags': '0x145'}


def verify_production_build():
    fingerprint = json.loads((NATIVE / 'build/build-flags.json').read_text())
    require(fingerprint['PROFILE'] == 'production', 'Not a production build')
    for key in ('CFLAGS', 'CPPFLAGS', 'EXTRADEFS', 'CXXFLAGS', 'ASFLAGS', 'LDFLAGS'):
        require(not re.search(r'-D\s*DOI_', fingerprint[key]), f'Diagnostic define in {key}')
    sources = [p for p in (NATIVE / 'source').rglob('*') if p.is_file()]
    require((NATIVE / 'doi3ds.elf').stat().st_mtime >= max(p.stat().st_mtime for p in sources),
            'ELF predates a source; rebuild before packaging')
    frames = []
    for path in (NATIVE / 'build').glob('*.su'):
        for line in path.read_text().splitlines():
            fields = line.split('\t')
            if len(fields) > 1:
                frames.append(int(fields[1]))
    require(frames and max(frames) <= 8192, 'Missing stack reports or frame exceeds 8192 bytes')
    return {'maximum_function_frame': max(frames), 'build_fingerprint': fingerprint}


def run(command, log, environment):
    with log.open('w') as stream:
        result = subprocess.run(command, cwd=ROOT, env=environment, stdout=stream, stderr=subprocess.STDOUT)
    if result.returncode:
        print(log.read_text()[-12000:], file=sys.stderr)
        raise RuntimeError(f'Command failed; see {log}')


def package(args):
    out = args.output.resolve()
    require(not out.is_relative_to(NATIVE), 'Output must be outside the native source folder')
    out.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env.setdefault('DEVKITPRO', '/opt/devkitpro')
    env.setdefault('DEVKITARM', env['DEVKITPRO'] + '/devkitARM')
    env['PATH'] = env['PATH'] + ':' + env['DEVKITPRO'] + '/tools/bin:' + env['DEVKITARM'] + '/bin'
    env['PYTHONDONTWRITEBYTECODE'] = '1'
    print(f'{validate_atlases(NATIVE / "gfx")} local atlas images verified', flush=True)
    if not args.skip_tests:
        run([sys.executable, '-m', 'unittest', 'discover', '-s', str(NATIVE / 'tests'), '-v'], out / 'tests.log', env)
    make = ['make', '-C', str(NATIVE), 'PROFILE=production', 'BUILD=build', 'OUTPUTDIR=.',
            'EXTRA_CFLAGS=', 'EXTRA_LDFLAGS=']
    if not args.package_only:
        if args.clean:
            run(make + ['clean'], out / 'clean.log', env)
        run(make + [f'-j{args.jobs}'], out / 'compilation.log', env)
    report = verify_production_build()
    makerom = args.makerom or shutil.which('makerom', path=env['PATH'])
    if args.fetch_makerom:
        from fetch_makerom import fetch
        makerom = str(fetch(out / 'tools/makerom'))
    require(bool(makerom), 'makerom missing: supply --makerom or --fetch-makerom')
    run([str(makerom), '-f', 'cia', '-o', str(out / 'doi3ds.cia'), '-rsf', str(NATIVE / 'doi3ds.rsf'),
         '-elf', str(NATIVE / 'doi3ds.elf'), '-icon', str(NATIVE / 'doi3ds.smdh'),
         '-DAPP_ROMFS=' + str(NATIVE / 'romfs'), '-ver', str(args.title_version)], out / 'compilation-cia.log', env)
    for name in ('doi3ds.3dsx', 'doi3ds.elf', 'doi3ds.smdh'):
        shutil.copy2(NATIVE / name, out / name)
    report.update(verify_artifacts(out, args.title_version))
    report['version'] = args.version
    report['tests_run'] = not args.skip_tests
    report['git_commit'] = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    (out / 'verification.json').write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    import qrcode
    import zxingcpp
    from PIL import Image
    url = f'https://raw.githubusercontent.com/{args.repository}/3ds-v{args.version}/doi3ds.cia'
    qr_name = f'QR-FBI-Zelda-DOI-v{args.version}.png'
    qr = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M, box_size=6, border=4)
    qr.add_data(url); qr.make(fit=True); qr.make_image().save(out / qr_name)
    decoded = zxingcpp.read_barcode(Image.open(out / qr_name))
    require(decoded is not None and decoded.text == url, 'QR decode did not match the CIA URL')
    (out / qr_name.replace('.png', '-url.txt')).write_text(url + '\n')
    source_name = f'sources-v{args.version}.zip'
    with zipfile.ZipFile(out / source_name, 'w', zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(NATIVE.rglob('*')):
            rel = path.relative_to(NATIVE)
            if not path.is_file() or any(p.startswith('build') or p in ('__pycache__', '.git') for p in rel.parts[:-1]):
                continue
            if path.suffix in ('.elf', '.3dsx', '.smdh', '.pyc', '.cxi', '.cia') or path.name == '.DS_Store':
                continue
            archive.write(path, Path('3ds') / rel)
    names = ['doi3ds.cia', 'doi3ds.3dsx', 'doi3ds.elf', 'doi3ds.smdh', qr_name, source_name]
    (out / 'SHA256SUMS.txt').write_text(''.join(hashlib.sha256((out / n).read_bytes()).hexdigest() + '  ' + n + '\n' for n in names))
    if args.update_root:
        for name in ('doi3ds.cia', 'doi3ds.3dsx', 'doi3ds.elf', 'doi3ds.smdh', qr_name, qr_name.replace('.png', '-url.txt')):
            shutil.copy2(out / name, ROOT / name)
    print(f'Verified native v{args.version}: {out}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', type=int, required=True)
    parser.add_argument('--title-version', type=int, required=True)
    parser.add_argument('--repository', default='DanFranza/The-Legend-of-Zelda-Dungeons-of-Infinity-and-Beyond-3DS')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--makerom', type=Path)
    parser.add_argument('--fetch-makerom', action='store_true')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--clean', action='store_true')
    parser.add_argument('--package-only', action='store_true')
    parser.add_argument('--skip-tests', action='store_true', help='Use only when the exact sources have already been tested separately')
    parser.add_argument('--update-root', action='store_true', help='Copy verified downloads into the repository root, without committing/publishing')
    args = parser.parse_args()
    require(args.version > 0 and 0 <= args.title_version <= 65535 and args.jobs > 0, 'Invalid version or job count')
    package(args)


if __name__ == '__main__':
    main()
