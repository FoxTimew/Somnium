"""Compose independent native glyph pixels in linear half precision, then encode once.
Only analytically fractional pixels permit one channel unit; opaque primaries stay exact.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import tempfile
from compare import read_png, write_png

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = ROOT / "engine/renderer/tests/reference/ui"
SCENE = REFERENCE / "scene.json"


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def scale_of(extent):
    return min(4, max(1, min(extent[0] // 960, extent[1] // 540)))


def rectangle(widget, extent):
    scale = scale_of(extent)
    x, y, width, height = [value * scale for value in widget["rect"]]
    anchor = widget.get("anchor", "topLeft")
    horizontal = "right" if anchor.endswith("Right") else "center" if anchor.endswith("Center") or anchor == "center" else "left"
    vertical = "bottom" if anchor.startswith("bottom") else "center" if anchor.startswith("center") else "top"
    if horizontal == "right":
        x = extent[0] - width - x
    elif horizontal == "center":
        x += (extent[0] - width) // 2
    if vertical == "bottom":
        y = extent[1] - height - y
    elif vertical == "center":
        y += (extent[1] - height) // 2
    return x, y, width, height


def decode(value):
    value /= 255
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def encode(value):
    value = max(0, min(1, value))
    return round(255 * (12.92 * value if value <= 0.0031308 else 1.055 * value ** (1 / 2.4) - 0.055))


def half(value):
    return struct.unpack("e", struct.pack("e", value))[0]


def compose(spec, products, extent, *, straight_alpha=False, reverse=False, double_encode=False):
    width, height = extent
    count = width * height
    canvas = [tuple(spec["clear"])] * count
    fractional = bytearray(count)
    cache = {}

    def paint(rect, sample):
        left, top, w, h = rect
        for y in range(max(0, top), min(height, top + h)):
            for x in range(max(0, left), min(width, left + w)):
                color = sample(x - left, y - top)
                alpha = color[3]
                if alpha == 0:
                    continue
                index = y * width + x
                key = canvas[index], color
                blended = cache.get(key)
                if blended is None:
                    prior = canvas[index]
                    multiplier = 1 if straight_alpha else alpha
                    blended = tuple(half(color[c] * multiplier + prior[c] * (1 - alpha)) for c in range(3)) + (half(alpha + prior[3] * (1 - alpha)),)
                    cache[key] = blended
                source_fractional = alpha not in (0, 1) or any(channel not in (0, 1) for channel in color[:3])
                fractional[index] = source_fractional or (alpha != 1 and fractional[index])
                canvas[index] = blended

    for surface in spec["scene_rectangles"]:
        # +Z normal/light give Lambert exactly one; ambient > 0 proves the SDR clamp.
        color = tuple(min(1, value * (1 + spec["ambient"])) for value in surface["factor"][:3]) + (1,)
        paint(rectangle(surface, extent), lambda _x, _y, color=color: color)

    manifest = json.loads((products / "font.json").read_text(encoding="utf-8"))
    font = manifest["scales"][scale_of(extent) - 1]
    coverage = (products / font["atlas"]).read_bytes()
    glyphs = {glyph["codepoint"]: glyph for glyph in font["glyphs"]}
    kerning = {(left, right): value for left, right, value in font["kerning"]}

    def text(rect, value, color, centered):
        pen, previous, left, right, top, bottom = 0, 0, 0, 0, 0, font["line_height"]
        positioned = []
        for character in value:
            code = ord(character)
            glyph = glyphs[code]
            pen += kerning.get((previous, code), 0)
            bx, by = glyph["bearing"]
            sx, sy, gw, gh = glyph["rect"]
            if gw and gh:
                left, right = min(left, pen + bx), max(right, pen + bx + gw)
                top, bottom = min(top, font["ascent"] + by), max(bottom, font["ascent"] + by + gh)
                positioned.append((pen + bx, font["ascent"] + by, sx, sy, gw, gh))
            pen += glyph["advance"]
            right = max(right, pen)
            previous = code
        x, y, rw, rh = rect
        assert right - left <= rw and bottom - top <= rh
        x -= left
        if centered:
            x += (rw - (right - left)) // 2
        y += (rh - (bottom - top)) // 2 - top
        for gx, gy, sx, sy, gw, gh in positioned:
            def sample(dx, dy, sx=sx, sy=sy):
                return (*color[:3], color[3] * coverage[(sy + dy) * font["width"] + sx + dx] / 255)
            paint((x + gx, y + gy, gw, gh), sample)

    widgets = list(spec["widgets"])
    if reverse:
        widgets.reverse()
    for widget in widgets:
        rect, color = rectangle(widget, extent), tuple(widget["color"])
        kind = widget["kind"]
        if kind in ("panel", "button"):
            paint(rect, lambda _x, _y, color=color: color)
        if kind in ("label", "button"):
            text(rect, widget["text"], tuple(widget.get("foreground", color)), kind == "button")
        if kind == "image":
            image = spec["image"]
            iw, ih = image["width"], image["height"]
            def sample(dx, dy):
                texel = image["pixels"][min(ih - 1, int((dy + .5) * ih / rect[3])) * iw + min(iw - 1, int((dx + .5) * iw / rect[2]))]
                return tuple(decode(texel[c]) * color[c] for c in range(3)) + (texel[3] / 255 * color[3],)
            paint(rect, sample)
    encoded = {}
    def pack(color):
        if color not in encoded:
            rgb = [encode(channel) for channel in color[:3]]
            if double_encode:
                rgb = [encode(channel / 255) for channel in rgb]
            encoded[color] = bytes([*rgb, round(255 * color[3])])
        return encoded[color]
    return b"".join(map(pack, canvas)), bytes(fractional)


def compare(actual, expected, fractional):
    if len(actual) != len(expected) or len(actual) != len(fractional) * 4:
        raise ValueError("UI image dimensions differ")
    violations = exact_violations = maximum = changed = 0
    diff = bytearray(len(actual))
    for pixel, allowance in enumerate(fractional):
        offset = pixel * 4
        errors = [abs(actual[offset + c] - expected[offset + c]) for c in range(4)]
        error = max(errors)
        maximum = max(maximum, error)
        changed += error != 0
        violations += error > allowance
        exact_violations += allowance == 0 and error != 0
        diff[offset:offset + 4] = bytes([*errors[:3], 255])
    return dict(passed=violations == 0, violations=violations, exact_violations=exact_violations,
                changed_pixels=changed, max_channel_error=maximum,
                fractional_pixels=sum(fractional)), bytes(diff)


def generate(products, verify=True):
    products = Path(products).resolve()
    spec = json.loads(SCENE.read_text(encoding="utf-8"))
    inputs = [SCENE, Path(__file__), ROOT / "engine/renderer/shaders/ui.vert.hlsl", ROOT / "engine/renderer/shaders/ui.frag.hlsl",
              ROOT / "engine/renderer/shaders/model.frag.hlsl", ROOT / "engine/renderer/shaders/model_ambient.frag.hlsl",
              ROOT / "engine/renderer/shaders/conventions.hlsli", ROOT / "engine/runtime/tests/fixtures/fonts/noto/products.json"]
    provenance = dict(method="CPU native atlas pixels, linear premultiplied composition, half quantization after each draw, single IEC sRGB encoding; never GPU readback",
        inputs={p.relative_to(ROOT).as_posix(): hashlib.sha256(p.read_bytes().replace(b"\r\n", b"\n")).hexdigest() for p in inputs},
        font_products={p.name: digest(p) for p in [products / "font.json", *[products / f"atlas-{s}.r8" for s in range(1, 5)]]}, images={})
    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)
        image = spec["image"]
        write_png(directory / image["file"], image["width"], image["height"], bytes(c for pixel in image["pixels"] for c in pixel))
        for extent in spec["extents"]:
            name = f"{extent[0]}x{extent[1]}"
            rgba, fractional = compose(spec, products, extent)
            write_png(directory / (name + ".png"), *extent, rgba)
            (directory / (name + ".mask.bin")).write_bytes(fractional)
            provenance["images"][name] = dict(image_sha256=digest(directory / (name + ".png")),
                mask_sha256=hashlib.sha256(fractional).hexdigest(), fractional_pixels=sum(fractional), scale=scale_of(extent))
        for source in directory.iterdir():
            target = REFERENCE / source.name
            if verify:
                assert target.read_bytes() == source.read_bytes(), f"UI reference differs: {target}"
            else:
                target.write_bytes(source.read_bytes())
    path = REFERENCE / "provenance.json"
    if verify:
        assert json.loads(path.read_text(encoding="utf-8")) == provenance, "UI provenance differs"
    else:
        path.write_text(json.dumps(provenance, indent=2) + "\n", encoding="utf-8", newline="\n")
    print("UI analytic native-scale references and fractional masks verified")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--products", type=Path, required=True)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--verify", action="store_true")
    modes.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    generate(args.products, args.verify)


if __name__ == "__main__":
    main()
