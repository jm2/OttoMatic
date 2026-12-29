#!/usr/bin/env python3
"""Generate Otto Matic's touch-control sprites (Data/Sprites/touch/touchNNN.tga).

The art is drawn procedurally to match the in-game HUD: brass gear rims like the
health/fuel meter backs, a chrome bezel, the dark teal glass of the infobar's
weapon/human frames, and mint glyphs that glow like the HUD's green meter ring.
The Punch button reuses the game's own fist icon (Data/Sprites/infobar/infobar005.tga).

Usage:  python3 tools/gen_touch_sprites.py [--preview out.png]
Requires Pillow and numpy. The sprite order must match TOUCH_SObjType in
src/Headers/sobjtypes.h.
"""

import argparse
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "Data", "Sprites", "touch")
FIST_PATH = os.path.join(ROOT, "Data", "Sprites", "infobar", "infobar005.tga")

SS = 1024          # supersampled working size
FINAL = 256        # shipped sprite size

BRASS_DARK = np.array([70, 52, 14], np.float32) / 255
BRASS_MID = np.array([190, 160, 66], np.float32) / 255
BRASS_HI = np.array([255, 238, 160], np.float32) / 255
CHROME_DARK = np.array([52, 58, 70], np.float32) / 255
CHROME_MID = np.array([122, 130, 145], np.float32) / 255
CHROME_HI = np.array([235, 242, 250], np.float32) / 255
GLASS = np.array([22, 37, 44], np.float32) / 255
GLYPH = np.array([196, 255, 178], np.float32) / 255
GLOW = np.array([90, 255, 90], np.float32) / 255

LIGHT = np.array([-0.45, -0.6, 0.66], np.float32)
LIGHT /= np.linalg.norm(LIGHT)


def grid():
    c = (np.arange(SS, dtype=np.float32) + 0.5) / SS * 2 - 1
    v, u = np.meshgrid(c, c, indexing="ij")
    r = np.sqrt(u * u + v * v)
    th = np.arctan2(v, u)
    return u, v, r, th


U, V, R, TH = grid()


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def ramp(t, dark, mid, hi):
    t = np.clip(t, 0, 1)[..., None]
    lo = dark + (mid - dark) * np.clip(t * 2, 0, 1)
    up = mid + (hi - mid) * np.clip(t * 2 - 1, 0, 1)
    return np.where(t < 0.5, lo, up)


def layer(rgb, alpha):
    """Premultiplied RGBA layer."""
    a = np.clip(alpha, 0, 1)[..., None]
    rgb = np.broadcast_to(rgb, a.shape[:2] + (3,))
    return np.concatenate([rgb * a, a], axis=-1)


def over(dst, src):
    return src + dst * (1 - src[..., 3:4])


def bevel_shade(inner, outer, height_scale=1.0):
    """Lambert+spec lighting of a rounded ring profile between radii inner..outer."""
    w = outer - inner
    t = np.clip((R - inner) / w, 0, 1)
    dp = math.pi / w * np.cos(math.pi * t) * height_scale * 0.18
    rr = np.maximum(R, 1e-4)
    nx = -dp * U / rr
    ny = -dp * V / rr
    nz = np.ones_like(R)
    n = np.sqrt(nx * nx + ny * ny + nz * nz)
    nx, ny, nz = nx / n, ny / n, nz / n
    diff = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
    hz = LIGHT + np.array([0, 0, 1], np.float32)
    hz /= np.linalg.norm(hz)
    spec = np.clip(nx * hz[0] + ny * hz[1] + nz * hz[2], 0, 1) ** 40
    return diff, spec


def gear_ring(inner, root, tip, teeth, phase=0.0):
    """Brass gear: solid ring inner..root plus rounded trapezoid teeth to tip."""
    tooth = 0.5 + 0.5 * np.cos(teeth * (TH + phase))
    tooth = smoothstep(0.25, 0.6, tooth)
    outer = root + (tip - root) * tooth
    edge = 1.5 / SS * 2
    a = smoothstep(inner - edge, inner + edge, R) * (1 - smoothstep(outer - edge, outer + edge, R))
    diff, spec = bevel_shade(inner, outer.max(), 1.2)
    # Directional sheen sweeps across the brass like the HUD meter backs.
    sheen = 0.5 + 0.5 * np.cos(TH * 2 + 2.2)
    t = 0.18 + 0.62 * diff + 0.22 * sheen * diff
    rgb = ramp(t, BRASS_DARK, BRASS_MID, BRASS_HI) + spec[..., None] * 0.55
    # Engraved groove and dark rim for definition.
    groove = np.exp(-((R - (inner + (root - inner) * 0.55)) / 0.008) ** 2)
    rgb = rgb * (1 - 0.45 * groove[..., None])
    rim = np.exp(-((R - outer) / 0.012) ** 2) + np.exp(-((R - inner) / 0.01) ** 2)
    rgb = rgb * (1 - 0.5 * np.clip(rim, 0, 1)[..., None])
    return layer(np.clip(rgb, 0, 1), a)


def chrome_ring(inner, outer):
    edge = 1.5 / SS * 2
    a = smoothstep(inner - edge, inner + edge, R) * (1 - smoothstep(outer - edge, outer + edge, R))
    diff, spec = bevel_shade(inner, outer, 1.6)
    band = 0.5 + 0.5 * np.sin(V * 5.0 + 0.6)
    t = 0.15 + 0.55 * diff + 0.3 * band * diff
    rgb = ramp(t, CHROME_DARK, CHROME_MID, CHROME_HI) + spec[..., None] * 0.7
    return layer(np.clip(rgb, 0, 1), a)


def glass_face(radius):
    edge = 1.5 / SS * 2
    a = 1 - smoothstep(radius - edge, radius + edge, R)
    depth = np.clip(R / radius, 0, 1)
    rgb = GLASS * (1.25 - 0.55 * depth[..., None] ** 2)
    face = layer(rgb, a * 0.86)
    # Glossy reflection: soft crescent toward the upper-left.
    hx, hy = -0.22 * radius, -0.30 * radius
    d = np.sqrt(((U - hx) / (radius * 0.78)) ** 2 + ((V - hy) / (radius * 0.52)) ** 2)
    gloss = (1 - smoothstep(0.55, 1.0, d)) * (1 - smoothstep(0.2, 0.9, (V - hy * 1.6) / radius + 0.6))
    gloss *= a * 0.20
    face = over(face, layer(np.array([0.85, 1.0, 0.95], np.float32), gloss))
    # Faint inner shadow under the bezel.
    shadow = smoothstep(radius * 0.80, radius, R) * a * 0.45
    face = over(face, layer(np.zeros(3, np.float32), shadow))
    return face


def mask_from_draw(fn):
    img = Image.new("L", (SS, SS), 0)
    d = ImageDraw.Draw(img)
    fn(d)
    return np.asarray(img, np.float32) / 255


def px(x, y):
    """Unit coords [-1,1] → supersampled pixels."""
    return ((x + 1) * 0.5 * SS, (y + 1) * 0.5 * SS)


def poly(points, rot=0.0, scale=1.0, ox=0.0, oy=0.0):
    cs, sn = math.cos(rot), math.sin(rot)
    out = []
    for x, y in points:
        x, y = x * scale, y * scale
        out.append(px(x * cs - y * sn + ox, x * sn + y * cs + oy))
    return out


def glyph_layers(mask, color=GLYPH, glow=GLOW, glow_radius=26, glow_strength=0.75):
    m_img = Image.fromarray((mask * 255).astype(np.uint8))
    blur = np.asarray(m_img.filter(ImageFilter.GaussianBlur(glow_radius)), np.float32) / 255
    outline = np.asarray(m_img.filter(ImageFilter.MaxFilter(13)), np.float32) / 255
    out = layer(glow, np.clip(blur * 1.6, 0, 1) * glow_strength)
    out = over(out, layer(np.array([0.02, 0.08, 0.05], np.float32), outline * 0.55))
    shade = (1.0 - 0.22 * np.clip((V + 0.4) / 0.9, 0, 1))[..., None]
    out = over(out, layer(np.clip(color * shade, 0, 1), mask))
    return out


def button_base(face_radius=0.64):
    img = layer(np.zeros(3, np.float32), np.zeros_like(R))
    # Soft drop shadow so the button separates from bright terrain.
    shadow = (1 - smoothstep(0.80, 0.99, np.sqrt((U - 0.03) ** 2 + (V - 0.05) ** 2))) * 0.45
    img = over(img, layer(np.zeros(3, np.float32), shadow))
    img = over(img, gear_ring(face_radius + 0.06, 0.86, 0.95, 14, phase=math.pi / 14))
    img = over(img, chrome_ring(face_radius - 0.005, face_radius + 0.07))
    img = over(img, glass_face(face_radius))
    return img


def finish(img, path):
    rgba = img.copy()
    a = rgba[..., 3:4]
    rgb = np.where(a > 1e-5, rgba[..., :3] / np.maximum(a, 1e-5), 0)
    straight = np.concatenate([np.clip(rgb, 0, 1), np.clip(a, 0, 1)], axis=-1)
    big = Image.fromarray((straight * 255 + 0.5).astype(np.uint8), "RGBA")
    # Downsample in premultiplied space to avoid dark fringes. The data is already
    # premultiplied, so it must be labeled RGBa: an RGBA resize premultiplies again.
    pm_bytes = (np.clip(rgba, 0, 1) * 255 + 0.5).astype(np.uint8)
    pm = Image.frombytes("RGBa", (pm_bytes.shape[1], pm_bytes.shape[0]), pm_bytes.tobytes())
    small_pm = np.asarray(pm.resize((FINAL, FINAL), Image.LANCZOS), np.float32) / 255
    sa = small_pm[..., 3:4]
    srgb = np.where(sa > 1e-4, small_pm[..., :3] / np.maximum(sa, 1e-4), 0)
    small = np.concatenate([np.clip(srgb, 0, 1), sa], axis=-1)
    out = Image.fromarray((small * 255 + 0.5).astype(np.uint8), "RGBA")
    if path:
        out.save(path, compression="tga_rle")
    return out, big


# ---------------------------------------------------------------- glyphs

ARROW = [(0, -0.40), (0.36, 0.02), (0.14, 0.02), (0.14, 0.36), (-0.14, 0.36), (-0.14, 0.02), (-0.36, 0.02)]


def g_arrow(rot):
    return mask_from_draw(lambda d: d.polygon(poly(ARROW, rot=rot, scale=0.95), fill=255))


def g_skip(direction):
    def draw(d):
        s = direction
        tri = [(-0.26 * s, -0.30), (0.20 * s, 0.0), (-0.26 * s, 0.30)]
        d.polygon(poly(tri, ox=-0.04 * s), fill=255)
        bar = [(0.20 * s, -0.30), (0.32 * s, -0.30), (0.32 * s, 0.30), (0.20 * s, 0.30)]
        d.polygon(poly(bar, ox=-0.04 * s), fill=255)
    return mask_from_draw(draw)


def g_pause():
    def draw(d):
        for x0 in (-0.24, 0.07):
            a = px(x0, -0.30)
            b = px(x0 + 0.17, 0.30)
            d.rounded_rectangle([a, b], radius=SS * 0.02, fill=255)
    return mask_from_draw(draw)


def g_check():
    def draw(d):
        pts = [px(-0.30, 0.02), px(-0.08, 0.24), px(0.32, -0.24)]
        d.line(pts, fill=255, width=int(SS * 0.085), joint="curve")
        for p in (pts[0], pts[2]):
            r = SS * 0.0425
            d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=255)
    return mask_from_draw(draw)


def g_back():
    def draw(d):
        w = int(SS * 0.075)
        # U-turn arrow: arc on the right, shaft along the bottom, head pointing left.
        box = [px(-0.06, -0.30), px(0.34, 0.14)]
        d.arc(box, start=270, end=90, fill=255, width=w)
        d.line([px(0.14, -0.30 + 0.035), px(-0.10, -0.30 + 0.035)], fill=255, width=w)
        d.line([px(0.14, 0.14 - 0.035), px(-0.16, 0.14 - 0.035)], fill=255, width=w)
        head = [(-0.34, -0.265), (-0.08, -0.45), (-0.08, -0.08)]
        d.polygon(poly(head, oy=0.0), fill=255)
    return mask_from_draw(draw)


def g_crosshair():
    def draw(d):
        w = int(SS * 0.05)
        r = 0.27
        d.ellipse([px(-r, -r), px(r, r)], outline=255, width=w)
        for a in range(4):
            ang = a * math.pi / 2
            p0 = (math.cos(ang) * 0.14, math.sin(ang) * 0.14)
            p1 = (math.cos(ang) * 0.42, math.sin(ang) * 0.42)
            d.line([px(*p0), px(*p1)], fill=255, width=w)
        c = 0.055
        d.ellipse([px(-c, -c), px(c, c)], fill=255)
    return mask_from_draw(draw)


def g_jump():
    def draw(d):
        chev = [(-0.32, 0.02), (0.0, -0.30), (0.32, 0.02), (0.32, 0.16), (0.0, -0.14), (-0.32, 0.16)]
        d.polygon(poly(chev, oy=-0.10), fill=255)
        d.polygon(poly(chev, oy=0.14), fill=255)
    return mask_from_draw(draw)


def g_camera():
    def draw(d):
        w = int(SS * 0.06)
        r = 0.31
        a0, a1 = -50.0, 230.0             # PIL angles: degrees clockwise from 3 o'clock
        d.arc([px(-r, -r), px(r, r)], start=a0, end=a1, fill=255, width=w)
        # Arrow head continuing the clockwise sweep at the end of the arc.
        ang = math.radians(a1)
        c = (math.cos(ang) * r, math.sin(ang) * r)
        tang = (-math.sin(ang), math.cos(ang))
        nrm = (math.cos(ang), math.sin(ang))
        hw, hl = 0.13, 0.15
        head = [(c[0] + tang[0] * hl, c[1] + tang[1] * hl),
                (c[0] + nrm[0] * hw - tang[0] * 0.02, c[1] + nrm[1] * hw - tang[1] * 0.02),
                (c[0] - nrm[0] * hw - tang[0] * 0.02, c[1] - nrm[1] * hw - tang[1] * 0.02)]
        d.polygon([px(*p) for p in head], fill=255)
        # Little movie camera at the center.
        d.rounded_rectangle([px(-0.14, -0.08), px(0.07, 0.09)], radius=SS * 0.012, fill=255)
        d.polygon([px(0.07, -0.01), px(0.16, -0.07), px(0.16, 0.09), px(0.07, 0.04)], fill=255)


    return mask_from_draw(draw)


def fist_layer():
    fist = Image.open(FIST_PATH).convert("RGBA")
    fist = fist.crop(fist.getbbox())          # the source icon has wide transparent margins
    # Fit the fist inside the glass face.
    target_w = int(SS * 0.50)
    target_h = int(target_w * fist.height / fist.width)
    fist = fist.resize((target_w, target_h), Image.LANCZOS)
    canvas = Image.new("RGBA", (SS, SS), (0, 0, 0, 0))
    canvas.alpha_composite(fist, ((SS - target_w) // 2, (SS - target_h) // 2))
    arr = np.asarray(canvas, np.float32) / 255
    a = arr[..., 3]
    glow_src = Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(28))
    glow = np.asarray(glow_src, np.float32) / 255
    out = layer(GLOW, np.clip(glow * 1.5, 0, 1) * 0.55)
    out = over(out, layer(arr[..., :3], a))
    return out


# ---------------------------------------------------------------- sprites

def stick_base():
    img = layer(np.zeros(3, np.float32), np.zeros_like(R))
    shadow = (1 - smoothstep(0.86, 1.0, np.sqrt((U - 0.02) ** 2 + (V - 0.035) ** 2))) * 0.35
    img = over(img, layer(np.zeros(3, np.float32), shadow))
    img = over(img, gear_ring(0.86, 0.93, 0.985, 28))
    img = over(img, chrome_ring(0.80, 0.865))
    img = over(img, glass_face(0.805))
    # Radar-scope rings and cross hairs, like Otto's HUD screens.
    rings = np.zeros_like(R)
    for rr in (0.30, 0.56):
        rings = np.maximum(rings, np.exp(-((R - rr) / 0.006) ** 2))
    cross = np.maximum(np.exp(-(U / 0.005) ** 2), np.exp(-(V / 0.005) ** 2)) * (R < 0.74)
    img = over(img, layer(GLOW, np.clip(rings * 0.30 + cross * 0.16, 0, 1) * (R < 0.80)))
    ticks = mask_from_draw(lambda d: [d.polygon(poly([(0, -0.76), (0.09, -0.63), (-0.09, -0.63)], rot=k * math.pi / 2), fill=255) for k in range(4)])
    img = over(img, glyph_layers(ticks, glow_radius=18, glow_strength=0.6))
    return img


def stick_nub():
    img = layer(np.zeros(3, np.float32), np.zeros_like(R))
    shadow = (1 - smoothstep(0.80, 0.98, np.sqrt((U - 0.04) ** 2 + (V - 0.07) ** 2))) * 0.5
    img = over(img, layer(np.zeros(3, np.float32), shadow))
    img = over(img, gear_ring(0.70, 0.86, 0.93, 12))
    # Chrome dome.
    rad = 0.72
    edge = 1.5 / SS * 2
    a = 1 - smoothstep(rad - edge, rad + edge, R)
    x, y = U / rad, V / rad
    z = np.sqrt(np.clip(1 - x * x - y * y, 0, 1))
    diff = np.clip(x * LIGHT[0] + y * LIGHT[1] + z * LIGHT[2], 0, 1)
    hz = LIGHT + np.array([0, 0, 1], np.float32)
    hz /= np.linalg.norm(hz)
    spec = np.clip(x * hz[0] + y * hz[1] + z * hz[2], 0, 1) ** 60
    horizon = 0.5 + 0.5 * np.tanh((y + 0.05) * 6)        # chrome horizon reflection
    t = 0.12 + 0.6 * diff + 0.25 * (1 - horizon) * diff
    rgb = ramp(t, CHROME_DARK, CHROME_MID, CHROME_HI) + spec[..., None] * 0.9
    img = over(img, layer(np.clip(rgb, 0, 1), a))
    # Glowing green core, like Otto's eyes.
    core = np.exp(-(R / 0.13) ** 2)
    img = over(img, layer(GLOW, core * 0.55))
    img = over(img, layer(GLYPH, np.exp(-(R / 0.05) ** 2) * 0.9))
    return img


def button(glyph=None, extra=None):
    img = button_base()
    if extra is not None:
        img = over(img, extra)
    if glyph is not None:
        img = over(img, glyph_layers(glyph))
    return img


def build():
    sprites = [
        ("StickBase", stick_base()),
        ("StickNub", stick_nub()),
        ("Blank", button()),
        ("Shoot", button(g_crosshair())),
        ("Jump", button(g_jump())),
        ("Punch", over(button_base(), fist_layer())),
        ("PrevWeapon", button(g_skip(-1))),
        ("NextWeapon", button(g_skip(+1))),
        ("Pause", button(g_pause())),
        ("Camera", button(g_camera())),
        ("DirUp", button(g_arrow(0.0))),
        ("DirDown", button(g_arrow(math.pi))),
        ("DirLeft", button(g_arrow(-math.pi / 2))),
        ("DirRight", button(g_arrow(math.pi / 2))),
        ("Confirm", button(g_check())),
        ("Back", button(g_back())),
    ]
    return sprites


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also write a contact sheet PNG here")
    ap.add_argument("--out", default=OUT_DIR)
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    sprites = build()
    smalls = []
    for i, (name, img) in enumerate(sprites):
        path = os.path.join(args.out, "touch%03d.tga" % i)
        small, _ = finish(img, path)
        smalls.append((name, small))
        print("%s  %s" % (path, name))

    if args.preview:
        cols = 8
        rows = (len(smalls) + cols - 1) // cols
        sheet = Image.new("RGBA", (cols * FINAL, rows * FINAL), (88, 122, 70, 255))
        # Checker of grass/sky tones to judge translucency over terrain.
        d = ImageDraw.Draw(sheet)
        for y in range(0, rows * FINAL, 32):
            for x in range(0, cols * FINAL, 32):
                if (x // 32 + y // 32) % 2:
                    d.rectangle([x, y, x + 31, y + 31], fill=(150, 170, 200, 255))
        for i, (_, small) in enumerate(smalls):
            sheet.alpha_composite(small, ((i % cols) * FINAL, (i // cols) * FINAL))
        sheet.save(args.preview)


if __name__ == "__main__":
    sys.exit(main())
