"""Mutation checks ensure the UI oracle rejects plausible composition regressions.
The allowance mask belongs to the reference, never to the candidate image.
"""
import argparse
import json
from pathlib import Path
from ui_reference import SCENE, compose, compare


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--products", type=Path, required=True)
    args = parser.parse_args()
    spec = json.loads(SCENE.read_text(encoding="utf-8"))
    expected, mask = compose(spec, args.products, (960, 540))
    assert compare(expected, expected, mask)[0]["passed"]
    mutated = bytearray(expected)
    mutated[0] = 1
    report, _ = compare(mutated, expected, mask)
    assert report["exact_violations"] == 1 and not report["passed"]
    for mutation in ["straight_alpha", "reverse", "double_encode"]:
        actual, _ = compose(spec, args.products, (960, 540), **{mutation: True})
        assert not compare(actual, expected, mask)[0]["passed"], mutation
    fractional = next(index for index, value in enumerate(mask) if value)
    mutated = bytearray(expected)
    offset = fractional * 4
    mutated[offset] += -2 if mutated[offset] > 253 else 2
    assert not compare(mutated, expected, mask)[0]["passed"]
    print("UI oracle rejects opaque witness, alpha, order, double encoding and fractional overflow mutations")


if __name__ == "__main__":
    main()
