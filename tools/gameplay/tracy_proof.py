"""Connects Tracy before the real module exchange and verifies zones from both generations.
Every trace/log stays on the runner; a missing collector or connection is a hard failure.
"""
from __future__ import annotations
import argparse
import csv
import json
import os
from pathlib import Path
import platform
import socket
import subprocess


def default_port() -> int:
    # Windows and WSL may share localhost; ordinary profiling clients keep port 8086.
    return {"Windows": 43270, "Linux": 43271, "Darwin": 43272}[platform.system()]


def verify_report(output: Path, zones: list[str], retained_images: int) -> dict:
    with (output / "zones.csv").open(encoding="utf-8", newline="") as stream:
        cells = {cell for row in csv.reader(stream) for cell in row}
    for zone in zones:
        if zone not in cells:
            raise RuntimeError(f"Captured trace lacks {zone}")
    report = json.loads((output / "module.json").read_text(encoding="utf-8"))
    exchanges = report.get("exchanges", [])
    if not report.get("tracy_connected") or not exchanges or not any(
            exchange["success"] for exchange in exchanges):
        raise RuntimeError("The project did not complete a connected module exchange")
    if exchanges[-1]["retained_images"] != retained_images:
        raise RuntimeError("The project did not reach its expected retained-image count")
    return {"zones": zones, "retained_images": retained_images}


def prove(capture: Path, exporter: Path, host: Path, modules: Path, assets: Path,
          products: Path, scenario: Path, output: Path,
          port: int | None = None) -> None:
    port = default_port() if port is None else port
    if not 1 <= port <= 65535:
        raise ValueError("Tracy proof port must be in [1,65535]")
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        if hasattr(socket, "SO_EXCLUSIVEADDRUSE"):
            probe.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        try:
            probe.bind(("0.0.0.0", port))
        except OSError as error:
            raise RuntimeError(f"Tracy proof port {port} is occupied; choose --port explicitly") from error
    environment = dict(os.environ)
    # Pinned Tracy reads this variable and disables its automatic port search.
    environment["TRACY_PORT"] = str(port)
    output.mkdir(parents=True, exist_ok=True)
    specification = json.loads(scenario.read_text(encoding="utf-8"))
    source = specification["scenario"]
    source["tracy"] = True
    source["modules"]["root"] = str(modules.resolve())
    resolved = output / "scenario.json"
    resolved.write_text(json.dumps(source, indent=2) + "\n", encoding="utf-8")
    trace = output / "gameplay.tracy"
    with (output / "capture.log").open("w", encoding="utf-8") as capture_log, \
            (output / "host.log").open("w", encoding="utf-8") as host_log:
        collector = subprocess.Popen([str(capture), "-a", "127.0.0.1", "-p", str(port), "-o", str(trace), "-f"],
                                     stdout=capture_log, stderr=subprocess.STDOUT)
        try:
            subprocess.run([str(host), str(products), str(assets), str(resolved), str(output / "module.json")],
                           check=True, stdout=host_log, stderr=subprocess.STDOUT, timeout=150,
                           env=environment)
            collector.wait(timeout=30)
            if collector.returncode:
                raise RuntimeError("Tracy collector failed; see capture.log")
        finally:
            if collector.poll() is None:
                collector.terminate()
                collector.wait(timeout=10)
    if not trace.is_file() or trace.stat().st_size == 0:
        raise RuntimeError("Tracy produced no trace")
    with (output / "zones.csv").open("w", encoding="utf-8", newline="") as stream:
        subprocess.run([str(exporter), str(trace)], check=True, stdout=stream, timeout=60)
    checked = verify_report(output, specification["zones"], specification["retained_images"])
    result = {"version": 1, "status": "validated", "port": port, "trace_bytes": trace.stat().st_size,
              **checked}
    (output / "result.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("capture", "exporter", "host", "modules", "assets", "products", "scenario", "output"):
        parser.add_argument("--" + name, required=True, type=Path)
    parser.add_argument("--port", type=int)
    args = parser.parse_args()
    prove(**vars(args))
