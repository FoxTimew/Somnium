# Creates tiny original PCM fixtures with known signed extrema and interleaved channels.
# Verification never rewrites fixtures; regeneration requires the explicit confirmation flag.
import argparse
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[2]
DESTINATION = ROOT / "engine/assets/tests/fixtures/audio"


def chunk(tag, payload):
    return tag + struct.pack("<I", len(payload)) + payload + bytes(len(payload) % 2)


def fixtures():
    files = {}
    descriptions = []
    for bits in (8, 16, 24, 32):
        denominator = 1 << (bits - 1)
        left = [-denominator, -denominator // 2, 0, denominator // 2, denominator - 1]
        for channels in (1, 2):
            samples = [value for pair in zip(left, reversed(left))
                       for value in (pair if channels == 2 else pair[:1])]
            payload = b"".join((value + 128).to_bytes(1, "little") if bits == 8 else
                               value.to_bytes(bits // 8, "little", signed=True) for value in samples)
            block = channels * (bits // 8)
            fmt = struct.pack("<HHIIHH", 1, channels, 48000, 48000 * block, block, bits)
            if channels == 2:
                fmt += b"\0\0"  # PCM WAVEFORMATEX with cbSize = 0.
            chunks = [chunk(b"fmt ", fmt), chunk(b"data", payload)]
            if bits == 32:
                chunks.reverse()  # Chunk order is not a dependency of the decoder.
            body = b"WAVE" + chunk(b"JUNK", b"odd") + b"".join(chunks)
            name = f"pcm{bits}-{'mono' if channels == 1 else 'stereo'}.wav"
            wave = b"RIFF" + struct.pack("<I", len(body)) + body
            files[name] = wave
            descriptions.append({"name": name, "bits": bits, "channels": channels,
                                 "rate": 48000, "frames": len(left),
                                 "samples": [value / denominator for value in samples],
                                 "sha256": hashlib.sha256(wave).hexdigest()})
    files["provenance.json"] = (json.dumps({"version": 1, "author": "Somnium",
        "license": "CC0-1.0", "generator": "tools/assets/generate_wav_fixtures.py",
        "fixtures": descriptions}, indent=2) + "\n").encode("utf-8")
    return files


def main():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    for name, data in fixtures().items():
        path = DESTINATION / name
        if args.verify:
            if not path.is_file() or path.read_bytes() != data:
                raise SystemExit(f"WAV fixture differs: {path}; use --confirm-regeneration explicitly")
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    print("WAV fixtures: 8 original integer PCM files verified" if args.verify else "WAV fixtures regenerated")


if __name__ == "__main__":
    main()
