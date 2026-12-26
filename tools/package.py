"""Build the USB archive or a self-contained browser edition from explicit inputs."""
import argparse
import json
from pathlib import Path
import struct
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'dist'
OUT.mkdir(exist_ok=True)
DEMOS = ('First Light', 'First Light - Arrangement', 'Jungle Pads')


def source(path):
    item = ROOT / path
    if item.is_symlink() or ROOT not in item.resolve().parents:
        raise ValueError(f'Unexpected path {item}')
    return item.read_bytes()


def usb(binary):
    exe = source(binary)
    if (exe[:6] != b'\x7fELF\x01\x01' or struct.unpack_from('<H', exe, 18)[0] != 40
            or b'/lib/ld-linux-armhf.so.3\0' not in exe or b'libSDL2-2.0.so.0\0' not in exe):
        raise SystemExit('Expected an ARM Linux armhf executable linked against SDL2.')
    for marker in (b'/Users/', b'/home/', b'/Volumes/', b'.debug_info'):
        if marker in exe:
            raise SystemExit('Strip debug data and machine-specific paths first.')
    files = {'phase1200': exe, 'Samples/': b'', 'Controls.txt': source('docs/Controls.txt'),
             'NOTICE.md': source('NOTICE.md')}
    for name in ('PHASE 1200.desktop', 'Start.sh', 'Readme.txt'):
        files[name] = source('usb/' + name)
    for name in DEMOS:
        path = name + '.phase.json'
        files[path] = source('demos/' + path)
    for name in ('CC0', 'DejaVu', 'cJSON'):
        path = 'licenses/' + name + '.txt'
        files[path] = source(path)
    result = OUT / 'PHASE-1200-Pandory.zip'
    with ZipFile(result, 'w') as archive:
        for name, data in sorted(files.items()):
            item = ZipInfo('Phase1200/' + name)
            item.create_system = 3
            mode = 0o100755 if name in ('phase1200', 'Start.sh', 'PHASE 1200.desktop') else 0o100644
            item.external_attr = (0o40755 << 16 | 16) if name.endswith('/') else mode << 16
            archive.writestr(item, data, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(result) as archive:
        if archive.testzip() or len(archive.namelist()) != len(files):
            raise ValueError('Bad archive')
        for name, data in files.items():
            if archive.read('Phase1200/' + name) != data:
                raise ValueError(name)
    print(result)


def web():
    html = source('web/index.html').decode()
    for name in ('tracker.js', 'song.js', 'project.js', 'bank.js'):
        content = source('web/' + name).decode()
        html = html.replace(f'<script src="{name}"></script>', '<script>' + content + '</script>')
    demo = json.loads(source('demos/Jungle Pads.phase.json'))
    data = json.dumps(demo, separators=(',', ':')).replace('<', r'\u003c')
    html = html.replace('/* bundled demo */', 'installJungle(' + data + ');')
    result = OUT / 'Phase-1200.html'
    result.write_text(html, encoding='utf-8')
    print(result)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('target', choices=['usb', 'web'])
    parser.add_argument('--binary', default='build/phase1200')
    args = parser.parse_args()
    if args.target == 'usb':
        usb(args.binary)
    else:
        web()
