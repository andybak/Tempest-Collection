"""TEMPEST 2500's launcher art (owner 2026-12-12: "re-colour the panel in lurid neon colours for this edition", title
"Tempest 2500, or Space Horse"): the Tempest 2000 cover re-coloured neon, and its own logo.
Usage: t2500_art.py <repo> [--preview]
  --preview: a sheet of the colourings in logs\\t2500_art\\sheet.png (nothing written to art\\panels)
  else:      art\\panels\\t2500.png (1200 x 1600) + t2500_logo.png"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

repo = sys.argv[1]
panels = os.path.join(repo, 'art', 'panels')

# Neon stops for a gradient map by brightness: black stays black, then deep violet, hot magenta, electric cyan, acid
# green, near-white yellow.
STOPS = [(0.00, (0, 0, 0)), (0.12, (40, 0, 90)), (0.30, (190, 0, 255)), (0.48, (255, 20, 170)),
         (0.64, (0, 230, 255)), (0.82, (90, 255, 40)), (1.00, (255, 255, 170))]


def gradient_map(lum, stops):
    out = np.zeros(lum.shape + (3,), np.float32)
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        m = (lum >= p0) & (lum <= p1)
        t = ((lum - p0) / (p1 - p0))[m][:, None]
        out[m] = np.array(c0, np.float32) * (1 - t) + np.array(c1, np.float32) * t
    return out


def hue_remap(rgb, shift_deg, sat_boost, val_gamma):
    im = Image.fromarray(rgb.astype(np.uint8), 'RGB').convert('HSV')
    hsv = np.array(im).astype(np.float32)
    hsv[..., 0] = (hsv[..., 0] + shift_deg / 360 * 256) % 256
    hsv[..., 1] = np.clip(hsv[..., 1] * sat_boost + 40, 0, 255)
    hsv[..., 2] = np.clip(255 * (hsv[..., 2] / 255) ** val_gamma, 0, 255)
    return np.array(Image.fromarray(hsv.astype(np.uint8), 'HSV').convert('RGB')).astype(np.float32)


def neon(img, mode):
    rgba = img.convert('RGBA')
    a = rgba.getchannel('A')
    rgb = np.array(rgba.convert('RGB')).astype(np.float32)
    lum = (rgb @ np.array([0.299, 0.587, 0.114], np.float32)) / 255
    if mode == 'map':        # pure gradient map
        out = gradient_map(lum, STOPS)
    elif mode == 'mix':      # the gradient map over the picture's own hues, half each, saturated hard
        hues = hue_remap(rgb, 200, 2.2, 0.85)
        out = 0.55 * gradient_map(lum, STOPS) + 0.45 * hues
    elif mode == 'hue':      # hue turned (reds -> magenta, blues -> cyan / green ...), saturation and brightness up
        out = hue_remap(rgb, 200, 2.4, 0.75)
    else:                    # 'split': hue turned by the picture's own hue band: reds magenta, yellows acid green,
        hsv = np.array(Image.fromarray(rgb.astype(np.uint8), 'RGB').convert('HSV')).astype(np.float32)
        h = hsv[..., 0] / 256 * 360
        target = np.select([(h < 25) | (h >= 330), h < 75, h < 170, h < 260],
                           [305.0, 95.0, 175.0, 185.0], 285.0)   # red->magenta, yellow->acid green, green->aqua,
        hsv[..., 0] = target / 360 * 256                            # blue->cyan, the rest violet
        grey = hsv[..., 1] < 70                                     # the near-greys (the night sky): deep violet
        hsv[..., 0] = np.where(grey, 275.0 / 360 * 256, hsv[..., 0])
        hsv[..., 1] = np.clip(hsv[..., 1] * 1.8 + 60, 0, 255)
        hsv[..., 2] = np.clip(255 * (hsv[..., 2] / 255) ** 0.7, 0, 255)
        out = np.array(Image.fromarray(hsv.astype(np.uint8), 'HSV').convert('RGB')).astype(np.float32)
    o = Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    o.putalpha(a)
    return o


def glow(im, radius, strength):
    """Adds a soft bloom of the bright parts (a neon sign's halo)."""
    rgb = np.array(im.convert('RGB')).astype(np.float32)
    bright = np.clip(rgb - 120, 0, 255) * (255 / 135)
    blur = np.array(Image.fromarray(bright.astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius))).astype(np.float32)
    out = 255 - (255 - rgb) * (255 - blur * strength) / 255   # screen
    o = Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    o.putalpha(im.getchannel('A'))
    return o


def font(path, size, variation=None):
    f = ImageFont.truetype(path, size)
    if variation:
        try:
            f.set_variation_by_name(variation)
        except Exception:
            pass
    return f


def gradient_text(size, text, fnt, stops_rgb, outline, outline_rgb, skew=0.0):
    """Text filled with a left-to-right neon gradient, a dark outline, in an RGBA image just big enough."""
    pad = outline + 30
    d0 = ImageDraw.Draw(Image.new('L', (1, 1)))
    bb = d0.textbbox((0, 0), text, font=fnt, stroke_width=outline)
    w, h = bb[2] - bb[0] + 2 * pad, bb[3] - bb[1] + 2 * pad
    org = (pad - bb[0], pad - bb[1])
    fill_mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(fill_mask).text(org, text, font=fnt, fill=255)
    stroke_mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(stroke_mask).text(org, text, font=fnt, fill=255, stroke_width=outline, stroke_fill=255)
    xs = np.linspace(0, 1, w)
    cols = gradient_map(xs[None, :].repeat(h, 0), stops_rgb)
    ys = np.linspace(0, 1, h)[:, None, None]
    cols = cols * (1.15 - 0.35 * ys)   # lighter at the top
    fill = Image.fromarray(np.clip(cols, 0, 255).astype(np.uint8), 'RGB')
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    out.paste(Image.new('RGBA', (w, h), outline_rgb + (255,)), (0, 0), stroke_mask)
    out.paste(fill.convert('RGBA'), (0, 0), fill_mask)
    if skew:
        out = out.transform((w + int(abs(skew) * h), h), Image.AFFINE, (1, skew, -abs(skew) * h if skew > 0 else 0, 0, 1, 0),
                            Image.BICUBIC)
    return out


def trim(im, pad=8):
    bb = im.getchannel('A').getbbox()
    return im.crop((max(0, bb[0] - pad), max(0, bb[1] - pad), min(im.width, bb[2] + pad), min(im.height, bb[3] + pad)))


def logo():
    """"TEMPEST 2500" big and chunky in a magenta - cyan - acid green gradient, ", or Space Horse" under it in a
    script hand, with a neon halo."""
    big = font(r'C:\Windows\Fonts\ariblk.ttf', 260)
    line1 = gradient_text(None, 'TEMPEST 2500', big,
                          [(0, (255, 40, 200)), (0.35, (190, 60, 255)), (0.65, (0, 230, 255)), (1, (120, 255, 60))],
                          14, (25, 0, 45), skew=-0.18)
    script = font(r'C:\Windows\Fonts\segoescb.ttf', 150)
    line2 = gradient_text(None, 'or Space Horse', script,
                          [(0, (120, 255, 60)), (0.5, (255, 240, 60)), (1, (255, 60, 200))], 10, (25, 0, 45))
    w = max(line1.width, line2.width + 260)
    h = line1.height + line2.height - 80
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    out.alpha_composite(line1, ((w - line1.width) // 2, 0))
    out.alpha_composite(line2, (w - line2.width - 40, line1.height - 95))
    # halo: the logo's colours, blurred, under it
    halo = out.filter(ImageFilter.GaussianBlur(22))
    a = np.array(halo.getchannel('A')).astype(np.float32) * 0.9
    halo.putalpha(Image.fromarray(a.astype(np.uint8)))
    base = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    base.alpha_composite(halo)
    base.alpha_composite(out)
    return trim(base, 6)


def cover(mode, with_logo=True):
    im = Image.open(os.path.join(panels, 't2k.png')).convert('RGB')
    out = glow(neon(im, mode), 18, 0.55)
    if not with_logo:
        return out
    # the cover's "TEMPEST 2000" (top, y < ~330) faded into black, the new logo on it
    w, h = out.size
    top, fade = 300, 160
    a = np.zeros((h, w), np.float32)
    a[:top] = 1
    a[top:top + fade] = np.linspace(1, 0, fade)[:, None] ** 1.6
    shade = Image.new('RGBA', (w, h), (8, 0, 20, 0))
    shade.putalpha(Image.fromarray((a * 255).astype(np.uint8)))
    out.alpha_composite(shade)
    lg = logo()
    lg.thumbnail((w - 70, 330), Image.LANCZOS)
    out.alpha_composite(lg, ((w - lg.width) // 2, 28))
    return out


modes = ['map', 'mix', 'hue', 'split']
if '--preview' in sys.argv:
    out_dir = os.path.join(repo, 'logs', 't2500_art')
    os.makedirs(out_dir, exist_ok=True)
    tiles = [Image.open(os.path.join(panels, 't2k.png')).convert('RGBA')] + [cover(m, False) for m in modes] + [cover('split')]
    sheet = Image.new('RGB', (300 * len(tiles), 400 + 140), (20, 20, 20))
    for i, t in enumerate(tiles):
        sheet.paste(t.convert('RGB').resize((300, 400)), (300 * i, 0))
    lg = logo()
    lg.thumbnail((900, 140))
    sheet.paste(lg, (10, 400), lg)
    sheet.save(os.path.join(out_dir, 'sheet.png'))
    print('sheet:', os.path.join(out_dir, 'sheet.png'), '(original,', ', '.join(modes) + ')')
else:
    mode = next((a[7:] for a in sys.argv if a.startswith('--mode=')), 'split')
    cover(mode).convert('RGB').save(os.path.join(panels, 't2500.png'))
    logo().save(os.path.join(panels, 't2500_logo.png'))
    print('wrote t2500.png (%s) + t2500_logo.png' % mode)
