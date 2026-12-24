#!/usr/bin/env python3
"""Make art/icon.png, the desktop app's icon (256 x 256, used by the Linux AppImage, port/scripts/appimage.sh).

Herby's first frame of the intro (converted/gfx/Intro1_Bobs.png, frame 1: 96 x 72 at x 176) cut to its pixels, scaled by
a whole number (sharp pixels) and centred on a transparent square. Run once by hand; art/icon.png is then artwork like
the others in art/ (it may be redrawn, this script would overwrite it):
    .buildtools/venv/bin/python tools/assets/make_icon.py
"""
import os
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SIZE = 256
MARGIN = 8

sheet = Image.open(os.path.join(ROOT, 'converted/gfx/Intro1_Bobs.png')).convert('RGBA')
herby = sheet.crop((176, 0, 176 + 96, 72))
herby = herby.crop(herby.getbbox())  # colour 32 (transparent) around him
scale = (SIZE - 2 * MARGIN) // max(herby.size)
herby = herby.resize((herby.width * scale, herby.height * scale), Image.NEAREST)
icon = Image.new('RGBA', (SIZE, SIZE), (0, 0, 0, 0))
icon.paste(herby, ((SIZE - herby.width) // 2, (SIZE - herby.height) // 2))
out = os.path.join(ROOT, 'art/icon.png')
icon.save(out, optimize=True)
print(f'{out}: Herby {herby.width // scale} x {herby.height // scale} scaled x{scale}')
