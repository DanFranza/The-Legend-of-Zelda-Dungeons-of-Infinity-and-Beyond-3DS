"""Fit the original Triforce sprite to the HOME Menu's 48px square icon."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]


def build():
    logo = Image.open(ROOT / 'gfx/generated_dungeon/sTriforce_0.png').convert('RGBA')
    logo = logo.crop(logo.getbbox())
    logo = logo.resize((40, round(40 * logo.height / logo.width)), Image.Resampling.NEAREST)
    icon = Image.new('RGBA', (48, 48), (0, 0, 0, 255))
    icon.alpha_composite(logo, ((48 - logo.width) // 2, (48 - logo.height) // 2))
    icon.convert('RGB').save(ROOT / 'icon.png')


if __name__ == '__main__':
    build()
