"""Reject project implementation inputs in a configured engine-only build.
Inspect generated targets, not leftover files from an earlier example build.
"""
import argparse
import json
from pathlib import Path


def validate(build, root):
    reply = build / ".cmake/api/v1/reply"
    index = json.loads(max(reply.glob("index-*.json"), key=lambda p: p.stat().st_mtime).read_text())
    model = json.loads((reply / index["reply"]["codemodel-v2"]["jsonFile"]).read_text())
    forbidden = [root / name for name in ("game", "sandbox", "examples", "assets")]
    count = 0
    for config in model["configurations"]:
        names = {item["name"] for item in config["targets"]}
        if "somnium_runtime" not in names or "somnium_fixture_module_game" not in names:
            raise ValueError("Engine-only iteration proof requires runtime and its autonomous module fixture")
        for item in config["targets"]:
            target = json.loads((reply / item["jsonFile"]).read_text())
            for source in target.get("sources", []):
                path = (root / source["path"]).resolve()
                if any(path.is_relative_to(folder) for folder in forbidden):
                    raise ValueError(f"Engine-only target {item['name']} depends on project input {path}")
            count += 1
    print(f"Engine-only codemodel: {count} targets, no game/sandbox/example/asset-root inputs")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    validate(args.build.resolve(), args.root.resolve())
