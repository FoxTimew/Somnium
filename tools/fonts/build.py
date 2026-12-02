#!/usr/bin/env python3
"""Build the isolated offline baker and verify its pinned input before rasterization.
Only products and the font licence enter the runtime asset root.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, help="Pinned engine fixture font directory")
    parser.add_argument("--font", type=Path, help="Project font declared by its manifest")
    parser.add_argument("--charset", type=Path)
    parser.add_argument("--license", type=Path)
    parser.add_argument("--tool-source", type=Path, default=Path(__file__).parent)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--ninja", required=True)
    parser.add_argument("--compiler", required=True)
    parser.add_argument("--stb", required=True)
    parser.add_argument("--json", required=True)
    args = parser.parse_args()
    if args.source:
        if args.font or args.charset or args.license:
            parser.error("--source cannot be combined with project font fields")
        font = args.source / "NotoSans-Regular.ttf"
        charset = args.source / "charset.json"
        license_path = args.source / "OFL.txt"
        provenance = json.loads((args.source / "provenance.json").read_text(encoding="utf-8"))
    else:
        if not (args.font and args.charset and args.license):
            parser.error("Provide --source or all of --font/--charset/--license")
        font, charset, license_path = args.font, args.charset, args.license
        provenance = None
    digest = hashlib.sha256(font.read_bytes()).hexdigest()
    if provenance and digest != provenance["font_sha256"]:
        raise SystemExit("Font source SHA mismatch; restore the pinned Git LFS font")
    spec = json.loads(charset.read_text(encoding="utf-8"))
    codes = spec.get("codepoints", [])
    if (spec.get("version") != 1 or spec.get("base_pixels") != 32 or
            not isinstance(codes, list) or not 1 <= len(codes) <= 256 or
            any(type(c) is not int or not 32 <= c <= 0x024f for c in codes) or
            codes != sorted(set(codes))):
        raise SystemExit("Invalid versioned Latin charset")
    subprocess.run([args.cmake, "-S", str(args.tool_source), "-B", str(args.build),
                    "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_OSX_DEPLOYMENT_TARGET=13.3",
                    f"-DCMAKE_MAKE_PROGRAM={args.ninja}", f"-DCMAKE_CXX_COMPILER={args.compiler}",
                    f"-DSOMNIUM_UTF8_MANIFEST={Path(__file__).resolve().parents[1] / 'host/utf8.manifest'}",
                    f"-DSTB_INCLUDE={args.stb}", f"-DJSON_INCLUDE={args.json}"], check=True)
    subprocess.run([args.cmake, "--build", str(args.build), "--parallel", "2"], check=True)
    executable = args.build / "bin" / ("somnium_font_bake.exe" if sys.platform == "win32" else "somnium_font_bake")
    subprocess.run([str(executable), str(font), str(charset),
                    str(args.output), digest], check=True)
    shutil.copyfile(license_path, args.output / license_path.name)


if __name__ == "__main__":
    main()
