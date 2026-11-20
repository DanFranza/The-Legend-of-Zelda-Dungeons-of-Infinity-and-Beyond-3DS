#!/usr/bin/env python3
"""Populate the supplemental atlas from an existing GameMaker sprite export."""
import argparse
import json
from pathlib import Path
from shutil import copyfile

from PIL import Image
from build_assets import (CHARACTERS, TUNICS, ID_STRIDE, TILESET_COLUMNS, TILE_STEP,
                          render_link_frames, tile_image, tunic_swap)


def mine_facades(export, dest):
    """GID 94, roof 4 and the three wall styles used in mine room 2."""
    atlas = Image.open(export / 'tilesets' / 'Tileset.png').convert('RGBA')

    def block(out, dx, dy, col, row, w=1, h=1):
        for iy in range(h):
            for ix in range(w):
                n = (row + iy) * ID_STRIDE + col + ix
                x, y = (n % TILESET_COLUMNS) * TILE_STEP + 2, (n // TILESET_COLUMNS) * TILE_STEP + 2
                out.alpha_composite(atlas.crop((x, y, x + 8, y + 8)), (dx + ix * 8, dy + iy * 8))

    for variant, wall in enumerate((2, 3, 0)):
        out = Image.new('RGBA', (96, 88))
        for i in range(12):
            col = 11 if i == 0 else 13 if i == 11 else 12
            for y in range(0, 57, 8):
                block(out, i * 8, y, col, 82 if y == 0 else 84 if y == 56 else 83)
            if wall != 2:
                wx = ((0 if i == 0 else 6 if i == 11 else 1 + ((i - 1) % 2)) if wall == 0
                      else (11 if i == 0 else 13 if i == 11 else 12))
                block(out, i * 8, 64, wx, 82 if wall == 0 else 85, 1, 2)
        if wall == 2:
            block(out, 0, 64, 7, 88, 4, 2)
            block(out, 32, 64, 10, 88, 1, 2)
            block(out, 40, 64, 11, 87, 2, 2)
            block(out, 56, 64, 7, 88, 5, 2)
        else:
            block(out, 32, 48, 14, 76, 4, 5)
            if wall == 0:
                block(out, 8, 64, 8, 82, 3, 2)
                block(out, 64, 64, 8, 82, 3, 2)
            else:
                for x in (64, 72, 80):
                    block(out, x, 64, 13, 87, 1, 2)
        out.save(dest / f'mine_store_{variant}.png')


def treasure_art(export, dest):
    source = export / 'sprites'
    names = [f'sShopKeeper{i}_{f}' for i in range(23) for f in range(2 if i in (4, 10) else 1)]
    names += ['sShopKeeper_Mines_0', 'sShopKeeper_Justin_0', 'sSoldOut_0', 'sShadow_Sign_0',
              'sItem_Treasure_Key_0', 'sItem_Treasure_Key_1']
    names += [f'sCursed_{i}' for i in range(28)]
    for name in names:
        copyfile(source / f'{name}.png', dest / f'{name}.png')
    # TreasureLarge_Open stamps a 4x3 block from tile (11, 0).
    opened = Image.new('RGBA', (32, 24))
    for y in range(3):
        for x in range(4):
            tile = tile_image(export, 11 + x, y).crop((0, 0, 8, 8))
            opened.alpha_composite(tile, (x * 8, y * 8))
    opened.save(dest / 'treasure_large_open.png')


def chest_hold_poses(export, dest):
    """LinkSprites_Construct composites this pose from the selected character sheet."""
    poses = json.loads(Path(__file__).with_name('link_sprites.json').read_text())
    for index, character in enumerate(CHARACTERS):
        for tunic in range(TUNICS):
            frame = render_link_frames(export, {'HoldingItem': poses['HoldingItem']}, character, tunic)
            frame['HoldingItem'][0].save(dest / f'chest_hold_{index}_{tunic}.png')


def death_poses(export, dest):
    """Composite LinkSpr_Dead with the source cuts and separate impact mark."""
    poses = {'Dead': {'w': 24, 'h': 32, 'orig': [8, 22], 'frames': [
        [['part', 88, 144, 16, 16, 0, 8, 1, 1], ['part', 32, 64, 16, 16, 2, 0, 1, 1]],
        [['part', 104, 144, 24, 16, 0, 7, 1, 1]],
        [['part', 104, 144, 24, 16, 0, 7, 1, 1]],
    ]}}
    with Image.open(export / 'sprites' / 'sLinkDeadFallHit_0.png') as mark:
        mark = mark.convert('RGBA')
    for index, character in enumerate(CHARACTERS):
        for tunic in range(TUNICS):
            frames = render_link_frames(export, poses, character, tunic)['Dead']
            impact = Image.new('RGBA', frames[1].size)
            impact.alpha_composite(mark, (15 - 5, 22 - 7))
            impact.alpha_composite(frames[1])
            frames[1] = impact
            for j, frame in enumerate(frames):
                frame.save(dest / f'dead_{index}_{tunic}_{j}.png')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("export", type=Path)
    args = parser.parse_args()
    source = args.export / "sprites"
    dest = Path(__file__).resolve().parents[1] / "gfx" / "generated_drinks"
    dest.mkdir(parents=True, exist_ok=True)
    for name, count in (("sItem_Pop", 27), ("sItem_GemBag", 1), ("sPopMachine", 1),
                        ("sItem_Food", 52), ("sSparkle", 4), ("sEnemy_Kyameron_Exploding", 5),
                        ("sExplosion_Large", 8), ("sEnemy_GuruBar", 1),
                        ("sPoof", 5), ("sPrisoner0", 3), ("sItem_Letter", 1), ("sNPC_OldLady", 4),
                        ("sEnemy_Chicken", 2), ("sEnemy_Chicken_Sweat", 2), ("sItem_Coupon", 6)):
        for i in range(count):
            file = f"{name}_{i}.png"
            copyfile(source / file, dest / file)
    for i in range(1, 14):
        for frame in sorted(source.glob(f"sPrisoner{i}_*.png")):
            copyfile(frame, dest / frame.name)
    for i in range(8):
        name = f"sPotExplosion_{i}.png"
        copyfile(source / name, dest / name)
    copyfile(source / "sItem_Bow_1.png", dest / "sItem_Bow_1.png")
    for name in ('sItem_Key_Master_0', 'sItem_MoonPearl_0', 'sHUD_MoonPearl_0', 'sHUD_MoonPearl_1', 'sHUD_MoonPearl_2', 'sItem_Treasure_1', 'sShadow_Large_0'):
        copyfile(source / f"{name}.png", dest / f"{name}.png")
    for col, row in ((82, 80), (83, 80), (84, 80), (81, 81), (85, 80), (80, 81), (82, 81), (83, 81), (84, 81), (82, 82), (83, 82), (84, 82), (15, 0), (16, 0), (17, 0), (15, 1), (16, 1), (17, 1), (15, 2), (16, 2), (17, 2)):
        tile_image(args.export, col, row).crop((0, 0, 8, 8)).save(dest / f"shop_{col}_{row}.png")
    for direction in ("Up", "Down", "Left", "Right"):
        for i in range(12):
            name = f"sPowder_{direction}_{i}.png"
            copyfile(source / name, dest / name)
    for col, row in ((56, 0), (57, 0), (61, 0), (57, 1), (56, 2), (61, 2),
                     (57, 2), (57, 3), (58, 2), (58, 3), (56, 3), (61, 3), (60, 1), (59, 2), (59, 3)):
        tile_image(args.export, col, row).crop((0, 0, 8, 8)).save(dest / f"jail_{col}_{row}.png")
    copyfile(source / 'sMiner_ShopKeeper_Down_0.png', dest / 'sMiner_ShopKeeper_Down_0.png')
    mine_facades(args.export, dest)
    treasure_art(args.export, dest)
    chest_hold_poses(args.export, dest)
    death_poses(args.export, dest)
    for i in range(7):
        name = f'sGameOver{i}_0.png'
        copyfile(source / name, dest / name)
    with Image.open(source / "sEnemy_Guru_Pal_0.png") as pal:
        palette = pal.convert("RGBA")
    for i in range(4):
        with Image.open(source / f"sEnemy_Guru_{i}.png") as src:
            frame = src.convert("RGBA")
        for kind in range(3):
            tunic_swap(frame, palette, kind).save(dest / f"guru_{kind}_{i}.png")


if __name__ == "__main__":
    main()
