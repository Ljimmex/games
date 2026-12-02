"""Build the Zakopane presentation DEM from Mapzen Terrarium tiles (Pillow, NumPy).
See docs/graphics/ASSETS.md for licensing, axes and the approximate registration.
"""
from io import BytesIO
from pathlib import Path
from urllib.request import urlopen
import math

import numpy as np
from PIL import Image

lat, lon = 49.2789, 19.9600
zoom, step, half = 13, 16, 144
pixels = 256 * 2**zoom
origin_x = (lon + 180) / 360 * pixels
origin_y = (1 - math.asinh(math.tan(math.radians(lat))) / math.pi) * pixels / 2
meters_per_pixel = math.cos(math.radians(lat)) * 40075016.686 / pixels
north, east = np.meshgrid(np.arange(-half, half+1)*step, np.arange(-half, half+1)*step, indexing="ij")
px = np.rint(origin_x + east / meters_per_pixel).astype(int)
py = np.rint(origin_y - north / meters_per_pixel).astype(int)
heights = np.empty(px.shape, dtype=np.uint16)
for tx in np.unique(px // 256):
    for ty in np.unique(py // 256):
        mask = (px // 256 == tx) & (py // 256 == ty)
        url = f"https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{zoom}/{tx}/{ty}.png"
        with urlopen(url, timeout=30) as response:
            tile = np.asarray(Image.open(BytesIO(response.read())).convert("RGB")).astype(float)
        r, g, b = tile[py[mask] % 256, px[mask] % 256].T
        heights[mask] = np.rint(r*256 + g + b/256 - 32768).astype(np.uint16)
out = Path(__file__).resolve().parents[1] / "data/hills/environments/krokiew-dem.png"
Image.fromarray(heights).save(out)
