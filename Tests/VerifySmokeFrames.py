#!/usr/bin/env python3
"""Check that smoke frame dumps show a rendered scene, and optionally that two
renderer builds (desktop GL Core vs OpenGL ES 3.0) draw the same frames.

Usage: VerifySmokeFrames.py <primary binary> [<comparison binary>]
"""

from __future__ import annotations

from collections import Counter
import os
from pathlib import Path
import subprocess
import sys
import tempfile

# The main menu plus a spread of levels covering fog, water, lava, the saucer
# level and the final boss, at 800x600. Levels 0, 3 and 7 also run at 640x480,
# where a stale vertex-attribute constant once miscolored a few dozen pixels.
TARGETS = ([(["--smoke-menu"], "800x600")]
           + [(["--smoke-level", str(level)], "800x600") for level in (0, 2, 3, 5, 6, 7, 9)]
           + [(["--smoke-level", str(level)], "640x480") for level in (0, 3, 7)])
FRAMES = 90

# Software rasterizers round a little differently between the two pipelines, but
# only by a few levels per channel. A pixel that is off by more than
# DIFFERENT_PIXEL_DELTA is a rendering difference, so allow almost none.
MAX_MEAN_ABS_DIFF = 2.0
MAX_DIFFERENT_PIXELS = 0.0001
DIFFERENT_PIXEL_DELTA = 24


def parse_ppm(path: Path) -> tuple[int, int, bytes]:
    raw = path.read_bytes()
    pos = 0
    tokens: list[bytes] = []
    while len(tokens) < 4:
        while pos < len(raw) and raw[pos] in b" \t\r\n":
            pos += 1
        if pos < len(raw) and raw[pos] == ord("#"):
            while pos < len(raw) and raw[pos] != ord("\n"):
                pos += 1
            continue
        start = pos
        while pos < len(raw) and raw[pos] not in b" \t\r\n#":
            pos += 1
        if pos == start:
            raise AssertionError(f"Malformed PPM header in {path}")
        tokens.append(raw[start:pos])
    pos += 1

    magic, w_tok, h_tok, maxval_tok = tokens
    if magic != b"P6":
        raise AssertionError(f"Expected a P6 PPM in {path}, got {magic!r}")
    width, height, maxval = int(w_tok), int(h_tok), int(maxval_tok)
    if maxval != 255 or width < 320 or height < 240:
        raise AssertionError(f"Unexpected PPM header in {path}: {width}x{height} maxval={maxval}")

    pixels = raw[pos:]
    if len(pixels) != width * height * 3:
        raise AssertionError(f"PPM payload length mismatch in {path}")
    return width, height, pixels


def dump_frame(binary: Path, target: list[str], size: str, out_ppm: Path) -> tuple[int, int, bytes]:
    label = f"{binary.parent.name} {' '.join(target)} at {size}"
    with tempfile.TemporaryDirectory(prefix="otto-frame-", dir=os.environ.get("TMPDIR") or None) as scratch:
        env = os.environ.copy()
        env.update(
            SDL_VIDEO_DRIVER=env.get("SDL_VIDEO_DRIVER", "offscreen"),
            SDL_AUDIO_DRIVER="dummy",
            LIBGL_ALWAYS_SOFTWARE="1",
            HOME=scratch,
            XDG_CONFIG_HOME=scratch,
            XDG_DATA_HOME=scratch,
            XDG_CACHE_HOME=scratch,
        )
        args = [str(binary), *target, "--smoke-frames", str(FRAMES), "--smoke-size", size,
                "--smoke-dump", str(out_ppm)]
        result = subprocess.run(args, env=env, cwd=binary.parent, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True, timeout=180)
        if result.returncode != 0 or "SMOKE: OK" not in result.stdout or not out_ppm.is_file():
            raise AssertionError(f"{label}: frame dump failed (exit {result.returncode}):\n{result.stdout}")

    width, height, pixels = parse_ppm(out_ppm)
    counts = Counter(pixels[i:i + 3] for i in range(0, len(pixels), 3))
    top_color, top_count = counts.most_common(1)[0]
    top_fraction = top_count / (width * height)

    # The menu opens on a mostly black starfield around the logo, so it only has
    # to show some stars and logo; levels must show a full scene.
    max_top_fraction = 0.995 if "--smoke-menu" in target else 0.85
    if len(counts) < 100:
        raise AssertionError(f"{label}: only {len(counts)} distinct colors; the frame looks blank")
    if top_fraction > max_top_fraction:
        raise AssertionError(f"{label}: {top_fraction:.1%} of the frame is {tuple(top_color)}")

    print(f"PASS: {label} rendered {width}x{height} ({len(counts)} colors, top color {top_fraction:.1%})",
          flush=True)
    return width, height, pixels


def compare_frames(a: tuple[int, int, bytes], b: tuple[int, int, bytes], label: str) -> None:
    wa, ha, pa = a
    wb, hb, pb = b
    if (wa, ha) != (wb, hb):
        raise AssertionError(f"{label}: resolution mismatch {wa}x{ha} vs {wb}x{hb}")

    total_abs_diff = 0
    different = 0
    for i in range(0, len(pa), 3):
        dr = abs(pa[i] - pb[i])
        dg = abs(pa[i + 1] - pb[i + 1])
        db = abs(pa[i + 2] - pb[i + 2])
        total_abs_diff += dr + dg + db
        if max(dr, dg, db) > DIFFERENT_PIXEL_DELTA:
            different += 1

    mad = total_abs_diff / (wa * ha * 3)
    diff_frac = different / (wa * ha)
    if mad > MAX_MEAN_ABS_DIFF or diff_frac > MAX_DIFFERENT_PIXELS:
        raise AssertionError(f"{label}: renderers differ: mean abs diff {mad:.3f} (limit {MAX_MEAN_ABS_DIFF}), "
                             f"{diff_frac:.3%} of pixels off by more than {DIFFERENT_PIXEL_DELTA} "
                             f"(limit {MAX_DIFFERENT_PIXELS:.2%})")
    print(f"PASS: {label} parity (mean abs diff {mad:.3f}, {diff_frac:.3%} pixels differ)", flush=True)


def main() -> None:
    if len(sys.argv) not in (2, 3):
        print(f"Usage: {sys.argv[0]} <primary binary> [<comparison binary>]", file=sys.stderr)
        sys.exit(2)

    primary = Path(sys.argv[1]).resolve(strict=True)
    comparison = Path(sys.argv[2]).resolve(strict=True) if len(sys.argv) == 3 else None

    with tempfile.TemporaryDirectory(prefix="otto-ppm-", dir=os.environ.get("TMPDIR") or None) as tmpdir:
        tmp = Path(tmpdir)
        for index, (target, size) in enumerate(TARGETS):
            frame_a = dump_frame(primary, target, size, tmp / f"a{index}.ppm")
            if comparison is not None:
                frame_b = dump_frame(comparison, target, size, tmp / f"b{index}.ppm")
                compare_frames(frame_a, frame_b, f"{' '.join(target)} at {size}")

    print("All frame checks passed.")


if __name__ == "__main__":
    main()
