"""Produce an analytic skinning oracle from weighted affine equations, never GPU pixels.
The text scene fixes geometry, lighting, probe positions and acceptance thresholds.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
from compare import read_png, write_png

ROOT = Path(__file__).resolve().parents[2]
SCENE = ROOT / "engine/renderer/tests/skinning_scene.json"
REFERENCE = SCENE.parent / "reference/skinning"


def color(scene, pose):
    scales = scene["singular_scale"] if pose["clip"] == 1 else scene["normal_scale"]
    weight = scene["weights"][scene["joints"].index(scene["normal_scale_joint"])]
    diagonal = [1 + weight * (scale - 1) for scale in scales]
    # The singular sample has exactly zero determinant: use the specified bind normal.
    normal = scene["normal"] if math.prod(diagonal) == 0 else [n / s for n, s in zip(scene["normal"], diagonal)]
    lambert = max(0, sum(a*b for a, b in zip(normal, scene["light"])) / math.sqrt(sum(n*n for n in normal)))
    encoded = 12.92 * lambert if lambert <= .0031308 else 1.055 * lambert ** (1/2.4) - .055
    return [math.floor(encoded * 255 + .5), 0, 0, 255], diagonal


def expected(scene, pose):
    width, height = scene["width"], scene["height"]
    rgba, diagonal = color(scene, pose)
    translation = 0 if pose["clip"] == 1 else pose["time"] * sum(w*v for w, v in zip(scene["weights"], scene["translation_speeds"]))
    points = [(p[0] * diagonal[0] + translation, p[1] * diagonal[1], p[2] * diagonal[2]) for p in scene["positions"]]
    lens = scene["camera"]
    depth = lens["singular_depth"] if pose["clip"] == 1 else lens["translation_depth"]
    focal = 1 / math.tan(lens["vertical_fov"] / 2)
    pixels = bytearray(bytes([round(c*255) for c in scene["clear"]]) * width * height)
    rectangles = []
    for mirror in [False, True]:
        transformed = []
        for x, y, z in points:
            if mirror:
                x, y, z = -x + scene["mirror_translation"][0], y + scene["mirror_translation"][1], z + scene["mirror_translation"][2]
            distance = depth - z
            if not lens["near"] < distance < lens["far"]:
                raise ValueError("Analytic quad must lie strictly inside camera depth range")
            transformed.append((x * focal / (width / height) / distance, y * focal / distance))
        left = (min(p[0] for p in transformed) + 1) * width / 2
        right = (max(p[0] for p in transformed) + 1) * width / 2
        top = (1 - max(p[1] for p in transformed)) * height / 2
        bottom = (1 - min(p[1] for p in transformed)) * height / 2
        if any(not math.isclose(v, round(v), abs_tol=1e-9, rel_tol=0) for v in [left, right, top, bottom]):
            raise ValueError("Analytic edges must coincide with pixel boundaries")
        bounds = list(map(round, [left, right, top, bottom]))
        rectangles.append(bounds)
        for y in range(bounds[2], bounds[3]):
            for x in range(bounds[0], bounds[1]):
                offset = (y * width + x) * 4
                pixels[offset:offset+4] = bytes(rgba)
    probes = []
    for x, y in pose["probes"]:
        if not (0 <= x < width and 0 <= y < height):
            raise ValueError("Probe outside image")
        offset = (y * width + x) * 4
        probes.append(dict(x=x, y=y, rgba=list(pixels[offset:offset+4])))
    return bytes(pixels), probes, rectangles


def digest(path):
    content = path.read_bytes()
    if path.suffix in [".json", ".gltf", ".py"]:
        content = content.replace(b"\r\n", b"\n")
    return hashlib.sha256(content).hexdigest()


def generate(verify):
    scene = json.loads(SCENE.read_text())
    REFERENCE.mkdir(parents=True, exist_ok=True)
    provenance = dict(version=1, method="analytic affine equations; no GPU-derived pixels",
                      source_hashes={str(path.relative_to(ROOT)).replace("\\", "/"): digest(path) for path in
                      [SCENE, Path(__file__), ROOT / "tools/assets/generate_skin_fixture.py",
                       ROOT / "engine/assets/tests/fixtures/skin.gltf", ROOT / "engine/assets/tests/fixtures/skin.bin"]}, poses={})
    for pose in scene["poses"]:
        rgba, probes, rectangles = expected(scene, pose)
        path = REFERENCE / (pose["name"] + ".png")
        if verify:
            width, height, actual = read_png(path)
            if (width, height) != (scene["width"], scene["height"]) or actual != rgba:
                raise ValueError("Reference differs: " + path.name)
        else:
            write_png(path, scene["width"], scene["height"], rgba)
        provenance["poses"][pose["name"]] = dict(image_sha256=digest(path), probes=probes, rectangles=rectangles)
    path = REFERENCE / "provenance.json"
    if verify:
        if json.loads(path.read_text()) != provenance:
            raise ValueError("Skinning reference provenance differs; explicit regeneration required")
    else:
        path.write_text(json.dumps(provenance, indent=2) + "\n", encoding="utf-8")
    print("Analytic skinning references verified: joint 84, mirrored winding, inverse-transpose and singular fallback")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    generate(args.verify)
