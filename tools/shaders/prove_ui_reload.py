"""Exercise live UI publications, rollback and recovery with a linear composition target.
The 8x8 oracle is analytical: half-alpha red/green over opaque blue, one sRGB encode.
"""
import argparse
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import threading
from publish import publish, sha
from reflection import canonical_bytes

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/gpu"))
from compare import write_png
from run import native_validation_error


def prove(args, report):
    executable, output = args.executable.resolve(), args.output.resolve()
    source = executable.parent / "assets/shaders"
    data = output / "data/shaders"
    data.mkdir(parents=True, exist_ok=True)
    manifest = data / "ui.program.json"
    initial = dict(vertex=source / "uiVertex.vsMain.vert.json", fragment=source / "uiFragment.psMain.frag.json")
    green = dict(initial, fragment=source / "reloadUiGreen.psMain.frag.json")
    layout = dict(initial, fragment=source / "reloadUiLayout.psMain.frag.json")
    baseline = publish("ui", initial, manifest)
    report.update(binary_sha256=sha(executable.read_bytes()), source_commit=os.getenv("GITHUB_SHA"), events=[])
    messages = queue.Queue()
    with (output / "validation.log").open("w", encoding="utf-8") as log:
        process = subprocess.Popen([str(executable), args.backend, str(data.parent), str(output), "ui"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log, text=True, encoding="utf-8", errors="replace", bufsize=1)

        def receive():
            for line in process.stdout:
                messages.put(line)
            messages.put(None)

        thread = threading.Thread(target=receive, daemon=True)
        thread.start()

        def response():
            line = messages.get(timeout=120)
            while line is not None and not line.startswith("{"):
                report.setdefault("engine_log", []).append(line.rstrip())
                line = messages.get(timeout=120)
            if line is None:
                raise RuntimeError("UI renderer stopped before its response; see validation.log")
            value = json.loads(line)
            report["events"].append(value)
            return value

        def command(op, **kwargs):
            process.stdin.write(json.dumps(dict(op=op, **kwargs)) + "\n")
            process.stdin.flush()
            return response()

        def render(name, green=False):
            if command("render", name=name) != {"event": "render", "name": name}:
                raise RuntimeError("Incomplete UI render response")
            actual = (output / (name + ".rgba")).read_bytes()
            if len(actual) != 8 * 8 * 4:
                raise RuntimeError("Unexpected UI image size")
            write_png(output / (name + ".png"), 8, 8, actual)
            for y in range(8):
                for x in range(8):
                    inside = 2 <= x < 6 and 2 <= y < 6
                    expected = ((0, 188, 188, 255) if green else (188, 0, 188, 255)) if inside else (0, 0, 255, 255)
                    for channel in range(4):
                        if abs(actual[(y * 8 + x) * 4 + channel] - expected[channel]) > (1 if inside else 0):
                            raise RuntimeError(f"UI reload analytical image differs: {name}")

        try:
            ready = response()
            if ready.get("generation") != baseline["generation"]:
                raise RuntimeError("UI initial publication was not loaded")
            report["device"] = ready["device"]
            render("initial")
            replacement = publish("ui", green, manifest)
            if replacement["layout_sha256"] != baseline["layout_sha256"]:
                raise RuntimeError("UI compatible candidate changed layout")
            watched = command("watch")
            if watched["diagnostic"] or watched["generation"] != replacement["generation"]:
                raise RuntimeError("UI watcher failed compatible replacement")
            render("green", True)
            staging = output / "invalid-stage"
            staging.mkdir(exist_ok=True)
            broken = json.loads(initial["fragment"].read_text())
            for descriptor in [*broken["formats"].values(), broken["reflection"], broken["layout"]]:
                shutil.copyfile(source / descriptor["file"], staging / descriptor["file"])
            for descriptor in broken["formats"].values():
                blob = bytes(32)
                (staging / descriptor["file"]).write_bytes(blob)
                descriptor.update(bytes=len(blob), sha256=sha(blob))
            broken_path = staging / initial["fragment"].name
            broken_path.write_bytes(canonical_bytes(broken))
            publish("ui", dict(initial, fragment=broken_path), manifest)
            value = command("reload")
            if value["ok"] or value["restart_required"] or value["generation"] != replacement["generation"]:
                raise RuntimeError("UI invalid artifact replaced a live pipeline")
            if not command("watch")["diagnostic"]:
                raise RuntimeError("UI invalid artifact has no diagnostic")
            command("watch")
            render("invalid-preserved", True)
            incompatible = publish("ui", layout, manifest)
            if incompatible["layout_sha256"] == baseline["layout_sha256"]:
                raise RuntimeError("UI tint type change is absent from layout")
            if json.loads(layout["fragment"].read_text())["counts"] != json.loads(initial["fragment"].read_text())["counts"]:
                raise RuntimeError("UI layout proof must preserve resource counts")
            value = command("reload")
            if value["ok"] or not value["restart_required"] or value["generation"] != replacement["generation"]:
                raise RuntimeError("UI layout change lacks dedicated restart result")
            if "redémarrage requis" not in command("watch")["diagnostic"]:
                raise RuntimeError("UI watcher lost restart diagnostic")
            command("watch")
            render("layout-preserved", True)
            publish("ui", initial, manifest)
            watched = command("watch")
            if watched["diagnostic"] or watched["generation"] != baseline["generation"]:
                raise RuntimeError("UI failed recovery")
            render("recovered")
            if command("reload")["changed"]:
                raise RuntimeError("UI unchanged generation rebuilt a pipeline")
            process.stdin.write('{"op":"quit"}\n')
            process.stdin.flush()
            process.stdin.close()
            if process.wait(timeout=30):
                raise RuntimeError("UI native validation or cleanup failed")
            if sum("[warning]" in line for line in report.get("engine_log", [])) != 2:
                raise RuntimeError("UI diagnostics repeated or missing")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=30)
            thread.join(timeout=5)
    validation = (output / "validation.log").read_text(encoding="utf-8")
    if native_validation_error(validation) or "Validation layers enabled" not in validation:
        raise RuntimeError("UI native validation failed or was not activated")
    report.update(status="validé", images=5, linear_composition=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--backend", choices=["direct3d12", "vulkan"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    report = dict(status="échec", backend=args.backend)
    try:
        prove(args, report)
        code = 0
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.SubprocessError, queue.Empty) as error:
        report["reason"] = str(error)
        code = 1
    (args.output / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2), flush=True)
    return code


if __name__ == "__main__":
    sys.exit(main())
