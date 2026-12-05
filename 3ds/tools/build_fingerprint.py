"""Update a build dependency only when its compiler/options/SDK change."""
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys


def fingerprint(environment=None):
    env = os.environ if environment is None else environment
    keys = ('CC', 'CFLAGS', 'CPPFLAGS', 'EXTRADEFS', 'CXXFLAGS', 'ASFLAGS', 'LDFLAGS', 'LIBS', 'PROFILE', 'CTRULIB')
    result = {key: env.get('DOI_BUILD_' + key, '') for key in keys}
    compiler = shlex.split(result['CC'])
    if not compiler:
        raise ValueError('Missing compiler identity')
    result['compiler_version'] = subprocess.check_output(compiler + ['--version'], text=True).strip()
    compiler_path = Path(shutil.which(compiler[0]) or compiler[0]).resolve()
    result['compiler_sha256'] = hashlib.sha256(compiler_path.read_bytes()).hexdigest()
    sdk = Path(result['CTRULIB'])
    # SDK libraries and their spec files can change without a GCC version bump.
    files = list((sdk / 'lib').glob('*.a')) + list((sdk / 'lib').glob('*.specs'))
    result['sdk'] = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(files)}
    return result


def write_if_changed(path, value):
    data = json.dumps(value, sort_keys=True, indent=2) + '\n'
    if not path.is_file() or path.read_text() != data:
        path.write_text(data)
        return True
    return False


if __name__ == '__main__':
    path = Path(sys.argv[1])
    value = fingerprint()
    changed = not path.is_file() or path.read_text() != json.dumps(value, sort_keys=True, indent=2) + '\n'
    if changed:
        # Older GNU make/filesystems can compare timestamps at whole-second
        # precision. Remove only this profile's objects so a rapid flag
        # change cannot be hidden by an equal timestamp.
        for obj in path.parent.glob('*.o'):
            obj.unlink()
        # Record the new identity only after invalidating all old objects.
        write_if_changed(path, value)
