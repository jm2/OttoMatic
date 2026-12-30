#!/usr/bin/env python3
"""Boot the real game headlessly: every level, the main menu, the touch overlay
layouts at phone and tablet sizes, and the smoke option validation.

Usage: StartupSmokeTests.py <path to OttoMatic binary>
"""

from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys
import tempfile

NUM_LEVELS = 10
FRAMES = 30


def run(binary: Path, args: list[str], expect_ok: bool = True, rejection: str | None = None,
        extra_env: dict[str, str] | None = None) -> str:
    with tempfile.TemporaryDirectory(prefix="otto-smoke-", dir=os.environ.get("TMPDIR") or None) as scratch:
        env = os.environ.copy()
        env.update(
            SDL_VIDEO_DRIVER=env.get("SDL_VIDEO_DRIVER", "offscreen"),
            SDL_AUDIO_DRIVER="dummy",
            LIBGL_ALWAYS_SOFTWARE="1",
            # Keep prefs and saves out of the runner's home directory.
            HOME=scratch,
            XDG_CONFIG_HOME=scratch,
            XDG_DATA_HOME=scratch,
            XDG_CACHE_HOME=scratch,
            UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1",
            # Mesa keeps process-lifetime allocations after SDL unloads the driver;
            # keep ASan errors fatal but leave leak checking to the unit tests.
            ASAN_OPTIONS="halt_on_error=1:detect_leaks=0",
        )
        if extra_env:
            env.update(extra_env)

        result = subprocess.run([str(binary), *args], env=env, cwd=binary.parent,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=180)
        output = result.stdout

        sanitizer_error = ("ERROR: AddressSanitizer" in output or "runtime error:" in output)
        if rejection is not None:
            passed = result.returncode != 0 and rejection in output and not sanitizer_error
        else:
            passed = (result.returncode == 0) == expect_ok and not sanitizer_error
            if expect_ok:
                passed = passed and "SMOKE: OK" in output

        label = " ".join(args)
        if extra_env:
            label = " ".join(f"{k}={v}" for k, v in extra_env.items()) + " " + label
        if not passed:
            raise AssertionError(f"FAIL: {label} (exit {result.returncode}):\n{output}")
        print(f"PASS: {label}", flush=True)
        return output


def main() -> None:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <OttoMatic binary>", file=sys.stderr)
        sys.exit(2)
    binary = Path(sys.argv[1]).resolve(strict=True)

    # Option validation.
    for value in ("-1", str(NUM_LEVELS), "garbage", "3x"):
        run(binary, ["--smoke-level", value, "--smoke-frames", "3"],
            rejection=f"--smoke-level expects a level number from 0 to {NUM_LEVELS - 1}")
    for value in ("0", "36001", "lots"):
        run(binary, ["--smoke-level", "0", "--smoke-frames", value], rejection="--smoke-frames expects a number")
    for value in ("1280", "0x720", "x", "1280x-1"):
        run(binary, ["--smoke-menu", "--smoke-frames", "3", "--smoke-size", value],
            rejection="--smoke-size expects WIDTHxHEIGHT")
    run(binary, ["--smoke-frames", "3"], rejection="require --smoke-level or --smoke-menu")
    run(binary, ["--smoke-level", "0"], rejection="require --smoke-frames")

    # Every level loads, simulates and draws, then shuts down cleanly.
    run(binary, ["--smoke-menu", "--smoke-frames", str(FRAMES)])
    for level in range(NUM_LEVELS):
        run(binary, ["--smoke-level", str(level), "--smoke-frames", str(FRAMES)])

    # The touch overlay in each layout, on a 20:9 phone and a 4:3 tablet.
    for size in ("2400x1080", "1024x768"):
        for preview, target in (("stick", ["--smoke-level", "0"]),
                                ("floating", ["--smoke-level", "4"]),
                                ("arrows", ["--smoke-level", "6"]),
                                ("menu", ["--smoke-menu"])):
            run(binary, [*target, "--smoke-frames", str(FRAMES), "--smoke-size", size],
                extra_env={"OTTO_SMOKE_TOUCH_PREVIEW": preview})

    print("All startup smoke tests passed.")


if __name__ == "__main__":
    main()
