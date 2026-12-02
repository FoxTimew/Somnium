#!/usr/bin/env python3
"""Verify baked bytes against committed cross-platform expectations, never GPU output.
Updating expectations requires an explicit command after an intentional font/tool change.
"""
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--products", type=Path, required=True)
    parser.add_argument("--expected", type=Path,
                        default=ROOT / "engine/runtime/tests/fixtures/fonts/noto/products.json")
    parser.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    expected = args.expected
    baseline = json.loads(expected.read_text(encoding="utf-8"))
    products = ["font.json", "OFL.txt", *[f"atlas-{scale}.r8" for scale in range(1, 5)]]
    result = {"version": 1,
              "inputs": {name: sha(ROOT / name) for name in baseline["inputs"]},
              "products": {name: sha(args.products / name) for name in products}}
    if args.confirm_regeneration:
        expected.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")
    elif baseline != result:
        raise SystemExit("Baked font differs from pinned input/product hashes; investigate before explicit regeneration")
    print("Font products: four native atlases, metrics and licence match pinned SHA-256")


if __name__ == "__main__":
    main()
