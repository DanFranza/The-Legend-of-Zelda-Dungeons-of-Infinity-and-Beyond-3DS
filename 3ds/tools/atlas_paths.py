"""Validate that atlas descriptions only reference committed local images."""
from pathlib import Path
import shlex


def validate(gfx):
    count = 0
    base = gfx.resolve()
    for atlas in sorted(gfx.glob('*.t3s')):
        for line in atlas.read_text().splitlines():
            if not line.strip() or line.lstrip().startswith(('--', '#')):
                continue
            names = shlex.split(line)
            if len(names) != 1:
                raise ValueError(f'{atlas}: expected exactly one image per line')
            name = Path(names[0])
            image = (base / name).resolve()
            if name.is_absolute() or not image.is_relative_to(base):
                raise ValueError(f'{atlas}: external image reference {name}')
            if not image.is_file():
                raise ValueError(f'{atlas}: missing image {name}')
            count += 1
    return count


if __name__ == '__main__':
    print(f'{validate(Path(__file__).resolve().parents[1] / "gfx")} local atlas images verified')
