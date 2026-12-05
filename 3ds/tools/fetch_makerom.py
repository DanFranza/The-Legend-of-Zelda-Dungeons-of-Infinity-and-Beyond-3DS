"""Download the official makerom 0.19.0 asset and verify its pinned SHA-256."""
import argparse
import hashlib
import io
from pathlib import Path
import platform
import urllib.request
import zipfile

ASSETS = {
    ('Linux', 'x86_64'): ('ubuntu_x86_64', '287b809dec064e0ad597e3d272c49ecb7eed41693d5ee6fef9d8a8aa24c2497e'),
    ('Darwin', 'arm64'): ('macos_arm64', 'ea222647bf362d1aa0d8b7570dc65e7968ce6b3d7b103e9cc815a99698d930e0'),
    ('Darwin', 'x86_64'): ('macos_x86_64', 'a52563e5549cd2dd84e9b8d1cb0d1fdf15ea9bd0f6241e2e178fe4e4bf3a9277'),
}


def fetch(destination):
    suffix, expected = ASSETS[(platform.system(), platform.machine())]
    url = f'https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.19.0/makerom-v0.19.0-{suffix}.zip'
    with urllib.request.urlopen(url, timeout=60) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError('makerom archive checksum mismatch')
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        members = [n for n in archive.namelist() if Path(n).name == 'makerom']
        if len(members) != 1:
            raise ValueError('Expected exactly one makerom executable')
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(archive.read(members[0]))
    destination.chmod(0o755)
    return destination


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    print(fetch(args.destination))
