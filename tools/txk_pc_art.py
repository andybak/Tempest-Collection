"""The TxK PC beta's launcher art from the PS Vita cover: "PS VITA" painted out, "PC BETA" written in its place, the
blues turned purple / red like the beta's intro. Usage: txk_pc_art.py <repo> [hue shift in degrees ...]
One shift: writes art\\panels\\txk_pc.png + txk_pc_logo.png. Several: a preview sheet in logs\\txkvr\\txk_pc_hues.png."""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

repo = sys.argv[1]
shifts = [float(a) for a in sys.argv[2:]] or [120.0]
panels = os.path.join(repo, 'art', 'panels')


def hue_shift(img, deg):
    rgba = img.convert('RGBA')
    a = rgba.getchannel('A')
    hsv = np.array(rgba.convert('RGB').convert('HSV')).astype(np.int32)
    hsv[..., 0] = (hsv[..., 0] + int(round(deg / 360 * 256))) % 256
    out = Image.fromarray(hsv.astype(np.uint8), 'HSV').convert('RGB').convert('RGBA')
    out.putalpha(a)
    return out


def cover():
    im = Image.open(os.path.join(panels, 'txk.png')).convert('RGB')
    px = np.array(im).astype(np.float32)
    # "PS VITA": about x 455..735, y 1540..1585 (1200 x 1600): painted out with the colours either side, plus the
    # picture's grain (from the same rows further left, its local mean taken away)
    x0, x1, y0, y1 = 430, 770, 1522, 1600
    left = px[y0:y1, x0 - 12:x0].mean(axis=1)
    right = px[y0:y1, x1:x1 + 12].mean(axis=1)
    t = np.linspace(0, 1, x1 - x0)[None, :, None]
    fill = left[:, None, :] * (1 - t) + right[:, None, :] * t
    src = px[y0:y1, 60:60 + (x1 - x0)]
    grain = src - np.array(Image.fromarray(src.astype(np.uint8)).filter(ImageFilter.GaussianBlur(6))).astype(np.float32)
    patch = fill + grain
    # feather the patch's edges into the picture
    m = np.ones((y1 - y0, x1 - x0), np.float32)
    f = 10
    for i in range(f):
        k = (i + 1) / (f + 1)
        m[:, i] *= k
        m[:, -1 - i] *= k
        m[i, :] = np.minimum(m[i, :], k)
    px[y0:y1, x0:x1] = px[y0:y1, x0:x1] * (1 - m[..., None]) + patch * m[..., None]
    im = Image.fromarray(np.clip(px, 0, 255).astype(np.uint8), 'RGB')
    # "PC BETA" in a bold geometric face, white, like the Vita mark (cap height ~46 px), with a soft glow
    font = ImageFont.truetype(r'C:\Windows\Fonts\bahnschrift.ttf', 64)
    try:
        font.set_variation_by_name('Bold')
    except Exception:
        pass
    text = 'PC BETA'
    layer = Image.new('L', im.size, 0)
    d = ImageDraw.Draw(layer)
    bb = d.textbbox((0, 0), text, font=font)
    w, h = bb[2] - bb[0], bb[3] - bb[1]
    x, y = 600 - w // 2 - bb[0], 1563 - h // 2 - bb[1]
    d.text((x, y), text, font=font, fill=255)
    glow = layer.filter(ImageFilter.GaussianBlur(10))
    base = im.convert('RGBA')
    base.alpha_composite(Image.merge('RGBA', [Image.new('L', im.size, 200), Image.new('L', im.size, 230),
                                               Image.new('L', im.size, 255), glow.point(lambda v: v * 0.6)]))
    base.alpha_composite(Image.merge('RGBA', [Image.new('L', im.size, 255)] * 3 + [layer]))
    return base


c = cover()
if len(shifts) == 1:
    hue_shift(c, shifts[0]).convert('RGB').save(os.path.join(panels, 'txk_pc.png'))
    hue_shift(Image.open(os.path.join(panels, 'txk_logo.png')), shifts[0]).save(os.path.join(panels, 'txk_pc_logo.png'))
    print('wrote txk_pc.png + txk_pc_logo.png, hue +%g' % shifts[0])
else:
    sheet = Image.new('RGB', (len(shifts) * 450, 600))
    for i, s in enumerate(shifts):
        p = hue_shift(c, s).convert('RGB')
        p.thumbnail((450, 600))
        sheet.paste(p, (i * 450, 0))
    sheet.save(os.path.join(repo, 'logs', 'txkvr', 'txk_pc_hues.png'))
    print('sheet', shifts)
