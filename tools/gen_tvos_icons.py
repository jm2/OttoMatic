#!/usr/bin/env python3
"""Generate the layered tvOS app icons.

Apple TV app icons are image stacks: the system shifts their layers against each
other for a parallax effect, and asset compilation wants at least two layers with
content. This builds, for both icon sizes:

- Back:  a deep-space starfield (opaque)
- Front: the Saturn-and-logo art from packaging/io.jor.ottomatic.png (transparent)

Output is deterministic. Needs Pillow and NumPy.

Usage: python3 tools/gen_tvos_icons.py [--preview preview.png]
"""

import argparse
import json
import os

import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "packaging", "io.jor.ottomatic.png")
BRAND = os.path.join(ROOT, "tvOSBuild", "OttoMatic", "Assets.xcassets", "App Icon & Top Shelf Image.brandassets")

STACKS = {
    "App Icon.imagestack": (400, 240),
    "App Icon - App Store.imagestack": (1280, 768),
}

ART_WIDTH_FRACTION = 0.64   # foreground width relative to the icon, inside the parallax safe area
SEED = 0x0770


def starfield(width: int, height: int) -> Image.Image:
    rng = np.random.default_rng(SEED + width)

    # Dark navy glow behind the planet, fading to near-black at the edges.
    yy, xx = np.mgrid[0:height, 0:width].astype(np.float32)
    r = np.sqrt(((xx - width * 0.5) / (width * 0.62)) ** 2 + ((yy - height * 0.46) / (height * 0.78)) ** 2)
    glow = np.clip(1.0 - r, 0.0, 1.0) ** 1.5
    center = np.array([16, 44, 64], np.float32)
    edge = np.array([0, 2, 3], np.float32)
    sky = edge + (center - edge) * glow[..., None]

    # Stars: mostly faint pinpoints, a few brighter ones with a soft halo.
    stars = np.zeros((height, width), np.float32)
    count = width * height // 700
    xs = rng.integers(0, width, count)
    ys = rng.integers(0, height, count)
    brightness = rng.uniform(0.15, 1.0, count) ** 2.2
    stars[ys, xs] = np.maximum(stars[ys, xs], brightness)
    halo = Image.fromarray((stars * 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(max(1.0, width / 640)))
    stars = np.maximum(stars, np.asarray(halo, np.float32) / 255 * 1.6)

    tint = np.array([215, 230, 255], np.float32)
    img = sky + np.clip(stars, 0, 1)[..., None] * tint
    return Image.fromarray(np.clip(img + 0.5, 0, 255).astype(np.uint8), "RGB")


def foreground(width: int, height: int) -> Image.Image:
    art = Image.open(ART).convert("RGBA")
    art = art.crop(art.getchannel("A").point(lambda a: 255 if a > 8 else 0).getbbox())

    target_w = round(width * ART_WIDTH_FRACTION)
    target_h = round(art.height * target_w / art.width)
    # Resize premultiplied so transparent pixels don't bleed dark fringes.
    art = art.convert("RGBa").resize((target_w, target_h), Image.LANCZOS).convert("RGBA")

    layer = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    layer.alpha_composite(art, ((width - target_w) // 2, (height - target_h) // 2))
    return layer


def write_imageset(stack: str, layer: str, filename: str, image: Image.Image) -> None:
    folder = os.path.join(BRAND, stack, f"{layer}.imagestacklayer", "Content.imageset")
    for old in os.listdir(folder):
        if old.endswith(".png"):
            os.remove(os.path.join(folder, old))
    image.save(os.path.join(folder, filename), optimize=True)
    contents = {
        "images": [{"filename": filename, "idiom": "tv", "scale": "1x"}],
        "info": {"author": "xcode", "version": 1},
    }
    with open(os.path.join(folder, "Contents.json"), "w", encoding="utf-8") as f:
        json.dump(contents, f, indent=2)
        f.write("\n")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also write the flattened icons side by side here")
    args = ap.parse_args()

    previews = []
    for stack, (w, h) in STACKS.items():
        back = starfield(w, h)
        front = foreground(w, h)
        write_imageset(stack, "Back", f"Back-{w}x{h}.png", back)
        write_imageset(stack, "Front", f"Front-{w}x{h}.png", front)
        flat = back.convert("RGBA")
        flat.alpha_composite(front)
        previews.append(flat)
        print(f"{stack}: wrote Back and Front layers at {w}x{h}")

    if args.preview:
        sheet = Image.new("RGBA", (sum(p.width for p in previews), max(p.height for p in previews)), (40, 40, 40, 255))
        x = 0
        for p in previews:
            sheet.alpha_composite(p, (x, 0))
            x += p.width
        sheet.save(args.preview)


if __name__ == "__main__":
    main()
