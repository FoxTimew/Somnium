#!/usr/bin/env python3
"""Independent integer raster coverage and linear source-over oracle.
GPU pixels are never used to generate a reference or a tolerance mask.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import platform
import re
import shutil
import subprocess
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/gpu"))
from compare import write_png


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def draw_list(spec, metrics, scale):
    def snap(value):
        return math.floor(value * scale + 0.5)

    def rectangle(rect):
        x, y, w, h = rect
        return [snap(x), snap(y), snap(x + w) - snap(x), snap(y + h) - snap(y)]

    draws = [{"rect": rectangle(p["rect"]), "texels": [0, 0, 1, 1], "color": p["color"]}
             for p in spec["panels"]]
    for label in spec["labels"]:
        x, baseline = label["position"]
        previous = None
        for character in label["text"]:
            code = ord(character)
            glyph = metrics["glyphs"][str(code)]
            x += metrics["kerning"].get(f"{previous}:{code}", 0)
            tx, ty, w, h = glyph["rect"]
            bx, by = glyph["bearing"]
            if w and h:
                draws.append({"rect": rectangle([x + bx, baseline + by, w, h]),
                              "texels": [tx, ty, w, h], "color": label["color"]})
            x += glyph["advance"]
            previous = code
    return {"width": snap(spec["reference_extent"][0]),
            "height": snap(spec["reference_extent"][1]), "draws": draws}


def encode(value):
    return 12.92 * value if value <= 0.0031308 else 1.055 * value ** (1 / 2.4) - 0.055


def decode(value):
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def reference(screen, atlas, atlas_width, srgb, intermediate=False):
    width, height = screen["width"], screen["height"]
    rgba = bytearray([0, 0, 0, 255]) * (width * height)
    fractional = bytearray(width * height)
    linear_pixels = [0.0] * (width * height * 3) if intermediate else None
    for draw in screen["draws"]:
        left, top, w, h = draw["rect"]
        tx, ty, tw, th = draw["texels"]
        color = draw["color"]
        for y in range(max(top, 0), min(top + h, height)):
            ay = ty + ((2 * (y - top) + 1) * th) // (2 * h)
            for x in range(max(left, 0), min(left + w, width)):
                ax = tx + ((2 * (x - left) + 1) * tw) // (2 * w)
                alpha = atlas[ay * atlas_width + ax] / 255 * color[3]
                pixel = y * width + x
                if alpha == 0:
                    continue
                fractional[pixel] = int(alpha != 1 or any(c not in (0, 1) for c in color[:3]))
                for channel in range(3):
                    if intermediate:
                        old = linear_pixels[pixel * 3 + channel]
                    else:
                        old = rgba[pixel * 4 + channel] / 255
                        old = decode(old) if srgb else old
                    linear = color[channel] * alpha + old * (1 - alpha)
                    if intermediate:
                        linear_pixels[pixel * 3 + channel] = struct.unpack('<e', struct.pack('<e', linear))[0]
                    else:
                        value = encode(linear) if srgb else linear
                        rgba[pixel * 4 + channel] = min(255, max(0, math.floor(value * 255 + 0.5)))
    if intermediate:
        for pixel in range(width * height):
            for channel in range(3):
                rgba[pixel * 4 + channel] = min(255, max(0, math.floor(encode(linear_pixels[pixel * 3 + channel]) * 255 + 0.5)))
    return bytes(rgba), fractional


def compare(actual, expected, fractional):
    if len(actual) != len(expected):
        raise ValueError("Readback extent mismatch")
    result = {"exact_pixels": 0, "fractional_pixels": 0, "different_pixels": 0,
              "max_error": 0, "exact_region_max_error": 0, "violations": 0}
    for pixel, tolerant in enumerate(fractional):
        error = max(abs(a - b) for a, b in zip(actual[pixel * 4:pixel * 4 + 4],
                                               expected[pixel * 4:pixel * 4 + 4]))
        result["fractional_pixels" if tolerant else "exact_pixels"] += 1
        result["different_pixels"] += error != 0
        result["max_error"] = max(result["max_error"], error)
        if not tolerant:
            result["exact_region_max_error"] = max(result["exact_region_max_error"], error)
        result["violations"] += error > (1 if tolerant else 0)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--backend", choices=["direct3d12", "vulkan"], required=True)
    args = parser.parse_args()
    source = Path(__file__).resolve().parent
    spec = json.loads((source / "spec.json").read_text(encoding="utf-8"))
    provenance = json.loads((source / "fonts/provenance.json").read_text(encoding="utf-8"))
    if digest(source / "fonts/NotoSans-Regular.ttf") != provenance["font_sha256"]:
        raise RuntimeError("Pinned font checksum mismatch")
    if spec["fractional_tolerance"] != 1 or spec["opaque_tolerance"] != 0:
        raise RuntimeError("Unexpected oracle contract")
    baked = json.loads((source / "bake_reference.json").read_text(encoding="utf-8"))
    for name in ["atlas.r8", "metrics.json"]:
        if digest(args.build / "atlas" / name) != baked[name]:
            raise RuntimeError(f"Offline bake is not byte-identical to the pinned atlas: {name}")
    metrics = json.loads((args.build / "atlas/metrics.json").read_text(encoding="utf-8"))
    atlas = (args.build / "atlas/atlas.r8").read_bytes()
    screens = [draw_list(spec, metrics, scale) for scale in spec["scales"]]
    args.output.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.build / "atlas/atlas.r8", args.output / "atlas.r8")
    shutil.copyfile(args.build / "atlas/metrics.json", args.output / "metrics.json")
    (args.output / "draws.json").write_text(json.dumps({"version": 1, "screens": screens,
        "atlas_width": metrics["width"], "atlas_height": metrics["height"]}, indent=2) + "\n", encoding="utf-8")
    executable = args.build / "bin" / ("spike_ui.exe" if platform.system() == "Windows" else "spike_ui")
    process = subprocess.run([str(executable), args.backend, str(args.build / "bin/assets/shaders"),
                              str(args.output), str(args.output)], capture_output=True, text=True, encoding="utf-8", errors="replace")
    log = process.stdout + process.stderr
    (args.output / "validation.log").write_text(log, encoding="utf-8")
    print(log)
    if process.returncode or re.search(r"Validation (?:Error|Warning)|D3D12 (?:ERROR|WARNING)|VUID-|SYNC-HAZARD", log):
        raise RuntimeError("GPU execution or validation layer failed")
    report = json.loads((args.output / "device.json").read_text(encoding="utf-8"))
    expected_names = {str(screen["width"]) + suffix for screen in screens
                      for suffix in ["-linear", "-srgb", "-float-srgb"]}
    if len(report["images"]) != len(expected_names) or {i["name"] for i in report["images"]} != expected_names:
        raise RuntimeError("Missing or duplicate GPU proof case")
    for image in report["images"]:
        if image["required"] != (image["intermediate"] or not image["srgb"]):
            raise RuntimeError("Invalid diagnostic/required classification")
    device = report["device"].lower()
    if platform.system() == "Windows" and "6600m" not in device:
        raise RuntimeError("Radeon RX 6600M required")
    if platform.system() == "Linux" and not any(name in device for name in ["llvmpipe", "lavapipe"]):
        raise RuntimeError("lavapipe required")
    for image in report["images"]:
        screen = next(s for s in screens if s["width"] == image["width"])
        expected, fractional = reference(screen, atlas, metrics["width"], image["srgb"], image["intermediate"])
        actual = (args.output / (image["name"] + ".rgba")).read_bytes()
        image.update(compare(actual, expected, fractional))
        write_png(args.output / (image["name"] + ".png"), image["width"], image["height"], actual)
        write_png(args.output / (image["name"] + "-reference.png"), image["width"], image["height"], expected)
        # Negative controls prove that neither the exact region nor blend tolerance can hide a corruption.
        for tolerant in (0, 1):
            index = fractional.index(tolerant) * 4
            wrong = bytearray(expected)
            wrong[index] = (wrong[index] + 8) % 256
            if not compare(wrong, expected, fractional)["violations"]:
                raise RuntimeError("Oracle negative control failed")
    report.update({"status": "failed" if any(i["violations"] for i in report["images"] if i["required"]) else "validated",
        "direct_srgb_status": "rejected" if any(i["violations"] for i in report["images"] if not i["required"]) else "within_tolerance_on_this_device",
        "atlas_sha256": digest(args.output / "atlas.r8"), "metrics_sha256": digest(args.output / "metrics.json"),
        "font_sha256": provenance["font_sha256"], "executable_sha256": digest(executable),
        "spec_sha256": digest(source / "spec.json"), "oracle_sha256": digest(Path(__file__)),
        "negative_controls": "exact and fractional corruption rejected for all nine images"})
    (args.output / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    if report["status"] != "validated":
        raise SystemExit(1)


if __name__ == "__main__":
    main()
