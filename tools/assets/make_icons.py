#!/usr/bin/env python3
"""The app icons, made from the one master art/icon.png (1024 x 1024 RGBA, transparent around the C and the paddle;
art/README.md). Called by port/scripts/web.sh with the assets (when the master or this file changed). Writes a file only
when its pixels change.
    build/work/icons/icon_256.png          Linux (AppImage, Flatpak): 256 x 256, transparent
    build/work/icons/favicon-32.png, -64   the web pages' favicon: the C and paddle cut to their box, transparent
    build/work/icons/apple-touch-icon.png  180 x 180 opaque on BG (iOS / iPadOS "Add to Home Screen" of the web app)
    build/work/ios/Assets.xcassets         the iOS app's asset catalog: AppIcon = one 1024 image, opaque on BG (an app
                                           icon must have no alpha); Xcode makes the other sizes. port/ios/project.yml
    build/work/icons/Crack.iconset         the macOS app's icon (port/scripts/macos_app.sh makes Crack.icns with
                                           iconutil): Apple's grid, a rounded square of 824 on 1024 with a soft shadow,
                                           BG with the master on it; 16 .. 1024 px
Not part of build/assets: the icon is no game asset, the same for the default and the original version (ORIGINAL=1),
and the original version's asset hashes (tools/assets/original.sha256) stay as they are."""
import json, os
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MASTER = f'{ROOT}/art/icon.png'
ICONS, IOS = f'{ROOT}/build/work/icons', f'{ROOT}/build/work/ios/Assets.xcassets'
BG = (0xD8, 0xD8, 0xD8)   # the background for the opaque forms (René 2026-12-25: tried on the iPhone)

def put(path, im):
    """save as PNG unless the file already holds the same pixels"""
    try:
        old = Image.open(path)
        if (old.size, old.mode, old.tobytes()) == (im.size, im.mode, im.tobytes()): return
    except (OSError, ValueError):
        pass
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path, optimize=True)

def put_text(path, text):
    if os.path.exists(path) and open(path, encoding='utf-8').read() == text: return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as f: f.write(text)

def opaque(im, size):
    out = Image.new('RGBA', im.size, BG + (255,))
    out.alpha_composite(im)
    return out.convert('RGB').resize((size, size), Image.LANCZOS)

master = Image.open(MASTER)
if master.size != (1024, 1024) or master.mode != 'RGBA':
    raise SystemExit(f'{MASTER}: must be 1024 x 1024 RGBA, is {master.size[0]} x {master.size[1]} {master.mode}')

put(f'{ICONS}/icon_256.png', master.resize((256, 256), Image.LANCZOS))

# the favicon is tiny: the shapes without the master's margin, centred in a square with a little room
box = master.crop(master.getbbox())
side = round(max(box.size) * 1.04)
tight = Image.new('RGBA', (side, side), (0, 0, 0, 0))
tight.alpha_composite(box, ((side - box.width) // 2, (side - box.height) // 2))
for s in (32, 64):
    put(f'{ICONS}/favicon-{s}.png', tight.resize((s, s), Image.LANCZOS))
put(f'{ICONS}/apple-touch-icon.png', opaque(master, 180))

info = {'author': 'xcode', 'version': 1}
put_text(f'{IOS}/Contents.json', json.dumps({'info': info}, indent=2) + '\n')
put_text(f'{IOS}/AppIcon.appiconset/Contents.json', json.dumps({'images': [
    {'filename': 'icon_1024.png', 'idiom': 'universal', 'platform': 'ios', 'size': '1024x1024'}], 'info': info}, indent=2) + '\n')
put(f'{IOS}/AppIcon.appiconset/icon_1024.png', opaque(master, 1024))

# macOS draws an app icon as it is (no mask): the rounded square with its margin is part of the picture
body, corner, inset = 824, 185, 100
mask = Image.new('L', (1024, 1024), 0)
ImageDraw.Draw(mask).rounded_rectangle((inset, inset, inset + body - 1, inset + body - 1), corner, fill=255)
shadow = Image.new('L', (1024, 1024), 0)
shadow.paste(mask.point(lambda a: a * 77 // 255), (0, 12))
mac = Image.new('RGBA', (1024, 1024), (0, 0, 0, 0))
mac.putalpha(shadow.filter(ImageFilter.GaussianBlur(14)))
face = Image.new('RGBA', (1024, 1024), BG + (255,))
face.alpha_composite(master.resize((body, body), Image.LANCZOS), (inset, inset))
mac.paste(face, (0, 0), mask)
for s in (16, 32, 128, 256, 512):
    put(f'{ICONS}/Crack.iconset/icon_{s}x{s}.png', mac.resize((s, s), Image.LANCZOS))
    put(f'{ICONS}/Crack.iconset/icon_{s}x{s}@2x.png', mac.resize((2 * s, 2 * s), Image.LANCZOS))
print('build/work/icons (incl. Crack.iconset), build/work/ios/Assets.xcassets: the icons from art/icon.png')
