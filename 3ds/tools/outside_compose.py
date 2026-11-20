"""Composes the level 0 start templates, "South" (where Link comes in) and "North" (the castle approach), from the original tileset.

The drawing rules are those of __Dungeon_Draw_FloorObjs.gml (water, pond edges) and
__Dungeon_Draw_SpecialObjs_Forced.gml (cliffs, castle wall, tower, hedge of bushes). The template is one
256 x 512 Tiled map; objects have a bottom-left origin. Everything is drawn into template space, with
a margin above the map for the castle.
"""
import random
from PIL import Image

TILESET_COLUMNS = 125
ID_STRIDE = 156
TILE_STEP = 12
MARGIN_TOP = 0
WIDTH = 256
HEIGHT = 512
FROG_ORIGIN = (9, 14)  # sFrog's origin: oNPC_Create adds it to the Tiled corner


class Tiles:
    def __init__(self, atlas_path):
        self.atlas = Image.open(atlas_path).convert('RGBA')

    def tile(self, col, row):
        tile_id = row * ID_STRIDE + col
        x, y = tile_id % TILESET_COLUMNS * TILE_STEP + 2, tile_id // TILESET_COLUMNS * TILE_STEP + 2
        return self.atlas.crop((x, y, x + 8, y + 8))


class Layer:
    """A template-space image; tiles are placed at template pixels (y may be negative down to -MARGIN_TOP)."""

    def __init__(self, tiles):
        self.tiles = tiles
        self.image = Image.new('RGBA', (WIDTH, HEIGHT + MARGIN_TOP), (0, 0, 0, 0))

    def put(self, col, row, x, y, mirror=False):
        tile = self.tiles.tile(col, row)
        if mirror:
            tile = tile.transpose(Image.FLIP_LEFT_RIGHT)
        px, py = int(x), int(y) + MARGIN_TOP
        sx, sy = max(0, -px), max(0, -py)
        ex, ey = min(8, WIDTH - px), min(8, self.image.height - py)
        if ex > sx and ey > sy:
            self.image.alpha_composite(tile.crop((sx, sy, ex, ey)), (px + sx, py + sy))

    def block(self, col, row, w, h, x, y):
        for j in range(h):
            for i in range(w):
                self.put(col + i, row + j, x + 8 * i, y + 8 * j)


def top_left(obj):
    # the game's exporter already stores the top-left corner: the door's bottom edge meets the castle wall's
    return obj['x'], obj['y']


def compose(template, tiles, seed=1):
    """Returns (floor, over, walls, bushes, door, frog): two Layers, the oWall rectangles (x, y, w, h, castle) in template pixels,
    the bush objects [(x, y, bombs)], the castle door rectangle and the Frog (x, y, text) or None.

    The walls are the ones the original creates. WallsUpper becomes one oWall per rectangle (Dungeon_Draw_Walls); a tree canopy (gid 231) adds a
    48 x 64 oWall from 8 pixels below its top (WallObj_Create("Objs_Upper", x, y + 8, 6, 8) in Dungeon_Draw_SpecialObjs_Forced); a sitting NPC adds
    a 16 x 8 oWall under its feet (oNPC_Sitting). Every other object is tile art that Link walks over, the path (gid 117 to 120) included.
    `castle` marks the wall the gate cuts its opening in: the one that holds the gate's top-left point (oCastleWallDoor's instance_position)."""
    rng = random.Random(seed)
    floor, over = Layer(tiles), Layer(tiles)
    for y in range(-MARGIN_TOP, HEIGHT, 16):
        for x in range(0, WIDTH, 16):
            floor.block(94, 86, 2, 2, x, y)
    walls = [(int(o['x']), int(o['y']), int(o['width']), int(o['height'])) for o in template['WallsUpper']]
    for obj in sorted(template['FloorObjs'], key=lambda o: o['gid']):
        x, y = top_left(obj)
        gid, rot = int(obj['gid']), int(obj['rotation'])
        for j in range(int(obj['height']) // 8):
            for i in range(int(obj['width']) // 8):
                tx, ty = x + 8 * i, y + 8 * j
                if gid == 117:
                    roll = rng.random()
                    if roll < 0.3:
                        tile = (37, 78)
                    elif rng.random() < 0.9:
                        tile = rng.choice([(37, 77), (36, 78), (38, 78), (37, 79)])
                    else:
                        tile = rng.choice([(35, 76), (39, 76), (35, 77), (39, 77)])
                elif gid in (118, 119):
                    row = 77 if gid == 118 else 76
                    tile = {0: (89, row), 90: (91, row), -90: (89, row + 2 if gid == 118 else 80), 180: (91, row + 2 if gid == 118 else 80)}[rot]
                elif gid == 120:
                    tile = {0: (90, 76), 90: (92, 78), -90: (88, 78), 180: (90, 80)}[rot]
                else:
                    continue
                floor.put(tile[0], tile[1], tx, ty)
    bushes, door, frog = [], None, None
    for obj in sorted(template['Objs'], key=lambda o: (o['gid'], o['y'], o['x'])):
        x, y = top_left(obj)
        gid = int(obj['gid'])
        w, h = int(obj['width']), int(obj['height'])
        if gid == 231:
            over.block(94, 76, 6, 5, x, y)
            walls.append((int(x), int(y) + 8, 48, 64))
        elif gid == 228:
            floor.block(94, 81, 6, 5, x, y)
        elif gid in (229, 230):
            col_top, col_wall = (93, 77) if gid == 229 else (100, 77), (93, 82) if gid == 229 else (100, 82)
            over.block(col_top[0], col_top[1], 1, 5, x, y)
            floor.block(col_wall[0], col_wall[1], 1, 2, x, y + 40)
        elif gid == 232:
            for i in range(w // 8):
                over.block(88, 87, 1, 5, x + 8 * i, y)
                floor.block(88, 92, 1, 2, x + 8 * i, y + 40)
        elif gid == 233:
            floor.block(89, 81, 4, 13, x, y)
        elif gid == 235:
            for j in range(h // 8):
                for i in range(w // 8):
                    floor.put(93, 87, x + 8 * i, y + 8 * j)
        elif gid == 236:
            door = (x, y, w, h)
        elif gid == 237:
            props = {p['name']: p['value'] for p in obj.get('properties', [])}
            bushes.append((int(x), int(y), props.get('Item') == 'oItem_Bombs'))
        elif gid == 209:
            props = {p['name']: p['value'] for p in obj.get('properties', [])}
            ox, oy = int(x) + FROG_ORIGIN[0], int(y) + FROG_ORIGIN[1]
            frog = (ox, oy, props['Dialogue'])
            walls.append((int(x), int(y) + 8, 16, 8))
    if door is not None:
        hit = [i for i, (wx, wy, ww, wh) in enumerate(walls) if wx <= door[0] < wx + ww and wy <= door[1] < wy + wh]
        assert len(hit) == 1, hit
    else:
        hit = []
    return floor, over, [w + (1 if i in hit else 0,) for i, w in enumerate(walls)], bushes, door, frog
