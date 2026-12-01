"""Author original CC0 mono PCM sounds without recordings or third-party material.
Integer synthesis and explicit regeneration keep the WAV bytes portable and reproducible.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[2]
DESTINATION = ROOT / "assets/audio"
RATE = 48000


def triangle(phase):
    return (4 * abs(phase % RATE - RATE // 2) - RATE) * 32767 // RATE


def noise(count, seed):
    result = []
    for _ in range(count):
        seed = (1664525 * seed + 1013904223) & 0xffffffff
        result.append((seed >> 16) - 32768)
    return result


def impact(count, seed, door=False):
    white = noise(count, seed)
    result, phase, smooth = [], 0, 0
    for index, value in enumerate(white):
        smooth = (3 * smooth + value) // 4
        phase += 180 + 400 * index // count if door else 95
        tone = triangle(phase)
        sample = (tone + smooth) // 2 if door else (tone + 3 * smooth) // 4
        # Two-millisecond attack, quadratic decay; never a discontinuous leading click.
        sample = sample * min(index, 96) * (count - 1 - index) ** 2 // (96 * count ** 2)
        result.append(sample)
    return result


def ambience():
    count = 4 * RATE
    white = noise(count, 0x534f4d4e)
    total = sum(white[-32:])
    result = []
    for index in range(count):
        total += white[index] - white[(index - 32) % count]
        # Circular filtering and whole cycles make the four-second loop seamless.
        sample = total // 64 + triangle(180 * index) // 18 + triangle(270 * index) // 30
        envelope = 28000 + 4000 * abs(index - count // 2) // (count // 2)
        result.append(sample * envelope // 32768)
    return result


def chime(count, notes):
    result, phase = [], 0
    duration = count // len(notes)
    for index in range(count):
        note = min(len(notes) - 1, index // duration)
        local = index % duration
        phase += notes[note]
        envelope = min(local, 96) * (duration - 1 - local)
        result.append(triangle(phase) * envelope // (4 * 96 * duration))
    return result


def generated():
    sounds = {"courtyard-step.wav": impact(5760, 0x53544550),
              "courtyard-door.wav": impact(28800, 0x444f4f52, door=True),
              "courtyard-ambience.wav": ambience(),
              "ui-navigate.wav": chime(2400, [660]),
              "ui-confirm.wav": chime(5760, [660, 880]),
              "ui-refuse.wav": chime(5760, [165]),
              "key-pickup.wav": chime(11520, [660, 880, 1320])}
    files, descriptions = {}, []
    for name, samples in sounds.items():
        assert samples and all(-32768 <= sample <= 32767 for sample in samples)
        pcm = struct.pack("<" + "h" * len(samples), *samples)
        wave = (b"RIFF" + struct.pack("<I", 36 + len(pcm)) + b"WAVEfmt " +
                struct.pack("<IHHIIHH", 16, 1, 1, RATE, RATE * 2, 2, 16) +
                b"data" + struct.pack("<I", len(pcm)) + pcm)
        files[name] = wave
        descriptions.append({"name": name, "frames": len(samples), "sample_rate": RATE,
                             "channels": 1, "pcm_bits": 16, "peak_integer": max(map(abs, samples)),
                             "sha256": hashlib.sha256(wave).hexdigest()})
    files["provenance.json"] = (json.dumps({"version": 1, "author": "Somnium",
        "license": "CC0-1.0", "generator": "tools/assets/generate_audio.py",
        "method": "integer triangle oscillators, seeded LCG noise, bounded envelopes; no recordings",
        "sounds": descriptions}, indent=2) + "\n").encode("utf-8")
    return files


def main():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    for name, data in generated().items():
        path = DESTINATION / name
        if args.verify:
            if not path.is_file() or path.read_bytes() != data:
                raise SystemExit(f"Original audio differs: {path}; regenerate explicitly")
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    print("Original CC0 mono PCM sounds verified" if args.verify else "Original sounds regenerated")


if __name__ == "__main__":
    main()
