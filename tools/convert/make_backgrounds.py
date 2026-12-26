"""Makes the v2 background pictures art/game_pic1..12.png from the plates of a public-domain book (by hand, not part of
the build; art/README.md).

usage: make_backgrounds.py <folder with the plates>      (plate_iii.png ... of Project Gutenberg eBook 42584)

Source: H. N. Hutchinson, "Extinct Monsters" (5th edition, London 1897), plates by Joseph Smit (1836-1929),
https://www.gutenberg.org/ebooks/42584 (pictures: https://www.gutenberg.org/cache/epub/42584/images/<plate>.png).

Per picture: a part of the plate (CROPS) scaled to the 176 x 193 pixels inside the bamboo frame, its greys spread over the
sepia ramp (10 free colours + black) with a light 4 x 4 ordered dither; the frame part comes from art/game_pic_border.png."""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ART = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../art')
W, H = 176, 193      # the picture area: x 16..191, y 1..193 of the 208 x 194 picture
# picture 1..12: plate, left edge, top edge, height of the part in plate pixels (its width: height * W / H)
CROPS = [
    ('plate_xii', 215, 8, 436),     # 1 pterodactyls
    ('plate_xxiii', 238, 8, 462),   # 2 moa
    ('plate_xx', 30, 14, 425),      # 3 mammoth
    ('plate_x', 238, 6, 450),       # 4 stegosaurus
    ('plate_xviii', 92, 12, 446),   # 5 ground sloth
    ('plate_ix', 188, 12, 440),     # 6 scelidosaurus
    ('plate_iii', 250, 12, 436),    # 7 plesiosaur
    ('plate_iv', 168, 14, 440),     # 8 brontosaurus
    ('plate_xi', 272, 60, 400),     # 9 triceratops
    ('plate_viii', 170, 8, 442),    # 10 iguanodon
    ('plate_xxv', 290, 8, 474),     # 11 Irish deer
    ('plate_vii', 270, 8, 462),     # 12 iguanodon at the palms
]
# the colours that are the same in every picture (the frame, bricks, ball, HUD use them)
FIXED = {0: 0x000, 1: 0xFFF, 2: 0xDDD, 3: 0xCCC, 4: 0xFCA, 6: 0xC97, 7: 0x777, 17: 0xBBC, 18: 0x99A}
# the picture's own colours, dark -> light; 30 must stay the darkest (outline and symbol of the bonus coins). 21..23 stay
# out of the pictures: the v2 enemies' colours (sprites 2 + 3 on the Amiga, René 2026-12-26; until then 23 was 0x986)
RAMP = {30: 0x210, 29: 0x321, 28: 0x432, 27: 0x542, 26: 0x653, 25: 0x764, 24: 0x875, 20: 0xA97, 19: 0xBA8, 16: 0xCB9}
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - 0.47


def rgb(v):
    return (v >> 8) * 17, (v >> 4 & 15) * 17, (v & 15) * 17


def lum(v):
    return float(np.dot(rgb(v), (0.299, 0.587, 0.114)))


def blur(a, r):
    """Gaussian blur of a float array (outside = 0)"""
    g = np.exp(-0.5 * (np.arange(-2 * r, 2 * r + 1) / r) ** 2)
    g /= g.sum()
    for axis in (0, 1):
        a = np.apply_along_axis(lambda v: np.convolve(v, g)[2 * r:2 * r + len(v)], axis, a)
    return a


def fill_paper(im):
    """the bare paper around the plate's ragged edge (white, connected to the image's edge) filled with the drawing's
    tones next to it: smooth from the known pixels, plus the grain of the drawing"""
    a = np.array(im, float)
    white = Image.fromarray(((np.array(im.filter(ImageFilter.GaussianBlur(3)), float) > 243) * 255).astype(np.uint8))
    big = Image.new('L', (im.width + 2, im.height + 2), 255)
    big.paste(white, (1, 1))
    ImageDraw.floodfill(big, (0, 0), 128)
    paper = Image.fromarray(((np.array(big)[1:-1, 1:-1] == 128) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(17))
    soft = np.array(im.filter(ImageFilter.GaussianBlur(1.5)), float)
    hole = (np.array(paper) > 0) & (soft > 150)         # a dark head or antler at the edge stays as drawn
    known = (~hole & (soft > 140)).astype(float)        # and gives no tone to the fill
    out, left = a.copy(), hole.copy()
    for r in (6, 12, 24, 48, 96, 192):      # the nearest scale that sees enough of the drawing
        k = blur(known, r)
        ok = left & (k > 0.08)
        out[ok] = (blur(a * known, r) / np.maximum(k, 1e-6))[ok]
        left &= ~ok
    grain = np.random.default_rng(1).normal(0, 9, a.shape)
    out[hole] += grain[hole]
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))


def main():
    src = sys.argv[1]
    border = np.array(Image.open(f'{ART}/game_pic_border.png'))
    assert border.shape == (194, 208)
    area = border[1:, 16:192] == 32
    cols = [0] + list(RAMP)
    tone = np.array([lum(({**FIXED, **RAMP})[c]) for c in cols])
    assert (np.diff(tone) > 0).all()
    pal = np.zeros((256, 3), np.uint8)
    for c, v in {**FIXED, **RAMP}.items():
        pal[c] = rgb(v)
    dither = np.tile(BAYER, (H // 4 + 1, W // 4))[:H, :W]
    for n, (plate, x, y, h) in enumerate(CROPS, 1):
        im = fill_paper(Image.open(f'{src}/{plate}.png').convert('L'))
        w = h * W / H
        assert x + w <= im.width and y + h <= im.height, (n, plate)
        im = im.resize((W, H), Image.LANCZOS, box=(x, y, x + w, y + h)).filter(ImageFilter.UnsharpMask(1, 60, 2))
        v = np.array(im, float)
        lo, hi = np.percentile(v, (1, 99))
        t = tone[0] + np.clip((v - lo) / (hi - lo), 0, 1) * (tone[-1] - tone[0])
        k = np.clip(np.searchsorted(tone, t, side='right') - 1, 0, len(tone) - 2)
        up = (t - tone[k]) / (tone[k + 1] - tone[k]) + 0.55 * dither > 0.5
        pic = border.copy()
        pic[1:, 16:192][area] = np.array(cols)[k + up][area]
        o = Image.fromarray(pic.astype(np.uint8))
        o.putpalette(pal.tobytes())
        o.save(f'{ART}/game_pic{n}.png', optimize=True)
        print(f'game_pic{n}.png  {plate}')


if __name__ == '__main__':
    main()
