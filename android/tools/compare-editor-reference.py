#!/usr/bin/env python3
"""Compare the user-approved portrait reference against an actual QA screenshot."""

import argparse
import hashlib
from pathlib import Path

from PIL import Image, ImageChops


REFERENCE_SHA256 = "fd3d60ddd97f64d7329d7485def4d8586a6a1081d2c1660feeaa905cf083aff7"
REFERENCE_SIZE = (1236, 2745)
REGIONS = (
    ("header", 0, 108),
    ("preview", 108, 1420),
    ("shortcuts", 1420, 1566),
    ("ruler and tracks", 1566, 2310),
    ("transport", 2310, 2457),
    ("tool row", 2457, 2745),
)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("screenshot", type=Path)
    cli.add_argument("--diff", type=Path, help="write a visual pixel-difference map")
    cli.add_argument("--detail", action="store_true", help="split the reference timeline into non-overlapping rows")
    args = cli.parse_args()

    if hashlib.sha256(args.reference.read_bytes()).hexdigest() != REFERENCE_SHA256:
        cli.error("reference SHA-256 does not match the approved image")

    with Image.open(args.reference) as reference, Image.open(args.screenshot) as actual:
        if reference.size != REFERENCE_SIZE or actual.size != REFERENCE_SIZE:
            cli.error(f"expected {REFERENCE_SIZE}, got reference={reference.size}, screenshot={actual.size}")
        delta = ImageChops.difference(reference.convert("RGBA"), actual.convert("RGBA"))

    r, g, b, a = delta.split()
    maximum = ImageChops.lighter(ImageChops.lighter(r, g), ImageChops.lighter(b, a))
    mask = maximum.point(lambda v: 255 if v else 0)
    width, height = REFERENCE_SIZE
    for name, top, bottom in REGIONS:
        count = mask.crop((0, top, width, bottom)).histogram()[255]
        print(f"{name}: {count:,} / {width * (bottom - top):,} pixels differ")
    if args.detail:
        for name, top, bottom in (("ruler", 1566, 1644), ("video", 1644, 1818),
                                  ("audio", 1818, 1950), ("remaining tracks", 1950, 2310)):
            print(f"  {name} [y={top}:{bottom}): {mask.crop((0, top, width, bottom)).histogram()[255]:,}")
    count = mask.histogram()[255]
    print(f"Total: {count:,} / {width * height:,} pixels differ; required: 0.")
    if args.diff:
        maximum.point(lambda v: 0 if not v else max(75, min(v * 4, 255))).save(args.diff)
    return int(count != 0)


if __name__ == "__main__":
    raise SystemExit(main())
