"""Bakes what Room_Title's Water and Backgrounds_1 layers look like once the effect layers above them have run.

Effect_Water (depth 700, _filter_heathaze) and Effect_Pixelate (depth 600, _filter_pixelate, g_CellSize 4) act on every layer
deeper than themselves. Neither moves: the heathaze's speeds are constants added to a texture coordinate (gm_pTime is never read)
and no GML touches the layer's parameters. The 3DS has no fragment shaders, so the result is computed once with the same
arithmetic as the GLSL in .build/shaders and shipped as a 400x225 texture.

The filter runs on the application surface, which for Room_Title is its view port, 1600x900: the view's 400x225 pixels are 4x4
surface pixels, and g_CellSize 4 snaps the heathaze's wobble back onto the view's own pixel grid.
"""
from PIL import Image

VIEW_W, VIEW_H = 400, 225
SCALE = 4  # the room's view port is 1600x900
SKY = (0x80, 0x90, 0xD8)  # Backgrounds_1's colour, FFD89080 read as ABGR
CELL = 4.0  # g_CellSize
# Effect_Water: g_Distort1Amount is 0, so only the second noise layer counts.
DISTORT2_SCALE = (10.0, 8.0)
DISTORT2_AMOUNT = 6.0
DISTORT2_SPEED = 0.028
NOISE = 64

# (sprite, x, y, xscale, yscale, tiled): the Water layer from the back to the front, as Room_Title lays them out. The 16-pixel
# wide strips carry a scale of about 25 because they repeat across the 400-pixel view (a stretched tree row is 25 pixels per
# tree, and the capture of the original in docs/screenshots/title.png shows the repeats); the castle's reflection is stretched.
WATER_LAYER = (
    ('sTitle_Water_Sky', -1, 180, 25.125, 1.0, True),
    ('sTitle_Water_Cloud', 0, 205, 1.0, 1.0, False),
    ('sTitle_Water_Cloud', 48, 205, 1.0, 1.0, False),
    ('sTitle_Water_Cloud', 336, 205, 1.0, 1.0, False),
    ('sTitle_Water_Castle', 360, 195, 1.7083334, 1.0666667, False),
    ('sTitle_Water_Mountain', 0, 180, 1.0, 1.0, False),
    ('sTitle_Water_Trees', 0, 168, 25.0, 1.0, True),
)


def render_surface(export, manifest):
    """The two layers at surface resolution: nearest-neighbour sprites over the sky colour, as float RGB."""
    width, height = VIEW_W * SCALE, VIEW_H * SCALE
    surface = [[SKY] * width for _ in range(height)]
    for name, x, y, xs, ys, tiled in WATER_LAYER:
        img = Image.open(export / 'sprites' / f'{name}_0.png').convert('RGBA')
        px = img.load()
        ox, oy = manifest[name]['origin']
        left, top = x - ox * (1 if tiled else xs), y - oy * ys
        span = img.width * xs
        x0, x1 = max(0, int(left * SCALE)), min(width, int((left + span) * SCALE) + 1)
        y0, y1 = max(0, int(top * SCALE)), min(height, int((top + img.height * ys) * SCALE) + 1)
        for sy in range(y0, y1):
            v = int((((sy + 0.5) / SCALE) - top) / ys)
            if not 0 <= v < img.height:
                continue
            row = surface[sy]
            for sx in range(x0, x1):
                at = ((sx + 0.5) / SCALE) - left
                if tiled and at >= span:
                    continue
                u = int(at) % img.width if tiled else int(at / xs)
                if not 0 <= u < img.width:
                    continue
                r, g, b, a = px[u, v]
                if a == 255:
                    row[sx] = (r, g, b)
                elif a:
                    k = a / 255.0
                    d = row[sx]
                    row[sx] = (r * k + d[0] * (1 - k), g * k + d[1] * (1 - k), b * k + d[2] * (1 - k))
    return surface


def wobble(surface, noise):
    """_filter_heathaze: every pixel reads the surface displaced by the noise texture (repeating, nearest) around 0.5."""
    height, width = len(surface), len(surface[0])
    npx = noise.load()
    out = [[None] * width for _ in range(height)]
    for y in range(height):
        ny = int((((y + 0.5) / NOISE) / DISTORT2_SCALE[1] + DISTORT2_SPEED) * NOISE) % NOISE
        for x in range(width):
            nx = int((((x + 0.5) / NOISE) / DISTORT2_SCALE[0]) * NOISE) % NOISE
            r, g = npx[nx, ny][:2]
            dx = (r / 255.0 - 0.5) * DISTORT2_AMOUNT
            dy = (g / 255.0 - 0.5) * DISTORT2_AMOUNT
            sx = min(max(int(x + 0.5 + dx), 0), width - 1)
            sy = min(max(int(y + 0.5 + dy), 0), height - 1)
            out[y][x] = surface[sy][sx]
    return out


def pixelate(surface, linear=True):
    """_filter_pixelate: the mean of 2x2 samples spread over each 4x4 cell.

    The samples sit on the corners shared by four texels (snapped + 1 and + 3), so with bilinear filtering each one is the
    mean of a 2x2 block and the four together are the cell's exact mean. With nearest filtering the corner falls on either
    side of the edge; `linear=False` takes the texel that starts at the sample."""
    height, width = len(surface), len(surface[0])
    cell = int(CELL)
    cells = []
    for cy in range(height // cell):
        row = []
        for cx in range(width // cell):
            if linear:
                taps = [surface[cy * cell + j][cx * cell + i] for j in range(cell) for i in range(cell)]
            else:
                taps = [surface[cy * cell + j][cx * cell + i] for j in (1, 3) for i in (1, 3)]
            row.append(tuple(sum(t[c] for t in taps) / len(taps) for c in range(3)))
        cells.append(row)
    return cells


def bake(export, manifest, linear=True):
    noise = Image.open(export / 'sprites' / '_filter_heathaze_noise_sprite_0.png').convert('RGBA')
    cells = pixelate(wobble(render_surface(export, manifest), noise), linear)
    img = Image.new('RGBA', (VIEW_W, VIEW_H))
    px = img.load()
    for y, row in enumerate(cells):
        for x, (r, g, b) in enumerate(row):
            px[x, y] = (int(r + 0.5), int(g + 0.5), int(b + 0.5), 255)
    return img
