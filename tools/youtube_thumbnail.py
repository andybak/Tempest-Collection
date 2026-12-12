"""YouTube thumbnail for the Tempest Collection 2.0 video (owner, 2026-12-12), from the same ingredients as
tools/steam_art.py / github_art.py: the launcher's covers with glowing edges, the arcade TEMPEST lettering, the 5x7
pixel font - plus TEMPEST 2500's neon cover (tools/t2500_art.py) in front.

python -I tools/youtube_thumbnail.py [out dir]      (default art\\youtube\\; art\\ is not in git)

  thumbnail_2.0_1280x720.png / .jpg   (YouTube: 1280 x 720, under 2 MB)
  thumbnail_2.0_1920x1080.png         (the same at 1.5x, for other uses)
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import steam_art as sa  # noqa: E402

sa.ACCENT.setdefault('t2500', (255, 60, 220))
GOLD = (255, 200, 40)
NEON = [(0.0, (255, 40, 200)), (0.45, (190, 60, 255)), (0.75, (0, 230, 255)), (1.0, (120, 255, 60))]


def ramp(n, stops):
    xs = np.linspace(0, 1, n)
    out = np.zeros((n, 3), np.float32)
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        m = (xs >= p0) & (xs <= p1)
        t = ((xs[m] - p0) / (p1 - p0))[:, None]
        out[m] = np.array(c0) * (1 - t) + np.array(c1) * t
    return out


def big_version(text, height):
    """'2.0' in heavy italic letters: a neon gradient, a dark outline, a halo in the gradient's colours."""
    f = ImageFont.truetype(r'C:\Windows\Fonts\ariblk.ttf', int(height * 1.32))
    stroke = max(3, height // 28)
    probe = ImageDraw.Draw(Image.new('L', (1, 1))).textbbox((0, 0), text, font=f, stroke_width=stroke)
    pad = height // 3
    w, h = probe[2] - probe[0] + 2 * pad, probe[3] - probe[1] + 2 * pad
    org = (pad - probe[0], pad - probe[1])
    fill_m = Image.new('L', (w, h), 0)
    ImageDraw.Draw(fill_m).text(org, text, font=f, fill=255)
    stroke_m = Image.new('L', (w, h), 0)
    ImageDraw.Draw(stroke_m).text(org, text, font=f, fill=255, stroke_width=stroke, stroke_fill=255)
    cols = ramp(w, NEON)[None, :, :].repeat(h, 0) * (1.2 - 0.4 * np.linspace(0, 1, h)[:, None, None])
    fill = Image.fromarray(np.clip(cols, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    word = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    word.paste(Image.new('RGBA', (w, h), (20, 0, 40, 255)), (0, 0), stroke_m)
    word.paste(fill, (0, 0), fill_m)
    sk = 0.16   # italic lean
    word = word.transform((w + int(sk * h), h), Image.AFFINE, (1, sk, -sk * h, 0, 1, 0), Image.BICUBIC)
    halo = word.filter(ImageFilter.GaussianBlur(height / 9))
    a = np.array(halo.getchannel('A')).astype(np.float32) * 1.4
    halo.putalpha(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)))
    out = Image.new('RGBA', word.size, (0, 0, 0, 0))
    out.alpha_composite(halo)
    out.alpha_composite(halo)
    out.alpha_composite(word)
    return out.crop(out.getchannel('A').getbbox())


def shadow(img, x, y, w, h, blur, alpha):
    s = Image.new('L', (w + 4 * blur, h + 4 * blur), 0)
    ImageDraw.Draw(s).rectangle([2 * blur, 2 * blur, 2 * blur + w, 2 * blur + h], fill=int(255 * alpha))
    s = s.filter(ImageFilter.GaussianBlur(blur))
    layer = Image.new('RGBA', s.size, (0, 0, 0, 0))
    layer.putalpha(s)
    img.alpha_composite(layer, (x - 2 * blur + blur // 2, y - 2 * blur + blur))


def thumbnail(W, H):
    k = W / 1280
    img = sa.backdrop(W, H, ['t2500', 't2k', 't3k', 'txk', 't4k', 't81'], dark=0.45)

    # the covers, a fanned stack on the right: the old ones behind, TEMPEST 2500 in front
    stack = [('t81', 0.6, 790, 70, 0.55), ('t4k', 0.6, 1175, 70, 0.55), ('t3k', 0.76, 1085, 125, 0.25),
             ('t2k', 0.76, 865, 125, 0.25), ('t2500', 1.0, 975, 200, 0.0)]
    for gid, sc, cx, top, dim in stack:
        ch = int(430 * sc * k)
        cw = int(ch * 0.75)
        x, y = int(cx * k - cw / 2), int(top * k)
        shadow(img, x, y, cw, ch, int(14 * k), 0.8)
        sa.framed(img, gid, x, y, cw, ch, glow=1.3 if gid == 't2500' else 1.0)
        if dim:
            img.alpha_composite(Image.new('RGBA', (cw, ch), (0, 0, 0, int(255 * dim))), (x, y))
        if gid == 't2500':
            sa.reflection(img, gid, x, y, cw, ch, frac=0.14, alpha=0.25)

    # the title on the left: TEMPEST / COLLECTION / 2.0, and three lines of what's new
    cx = int(330 * k)
    bottom = sa.title(img, cx, int(30 * k), int(round(13 * k)), glow=1.25)
    ver = big_version('2.0', int(170 * k))
    img.alpha_composite(ver, (cx - ver.width // 2 - int(10 * k), bottom + int(6 * k)))
    y = bottom + int(6 * k) + ver.height + int(10 * k)
    unit = max(2, int(round(5.4 * k)))
    for line, col in (('TEMPEST 2000 NATIVE', GOLD), ('NEW: TEMPEST 2500', (255, 90, 230)),
                      ('SPINNER + MOUSE', (110, 230, 255))):
        sa.glow_text(img, line, cx, y, unit, col, 1.2)
        y += unit * 10
    return img.convert('RGB')


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(sa.ROOT, 'art', 'youtube')
    os.makedirs(out, exist_ok=True)
    t = thumbnail(1280, 720)
    t.save(os.path.join(out, 'thumbnail_2.0_1280x720.png'))
    t.save(os.path.join(out, 'thumbnail_2.0_1280x720.jpg'), quality=92)
    thumbnail(1920, 1080).save(os.path.join(out, 'thumbnail_2.0_1920x1080.png'))
    for n in os.listdir(out):
        print('%-34s %6.0f KB' % (n, os.path.getsize(os.path.join(out, n)) / 1024))


if __name__ == '__main__':
    main()
