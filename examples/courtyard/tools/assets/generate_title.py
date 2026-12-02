"""Derive the lot-1 title demo from the preserved courtyard and its v1 mapping.
Source scenes stay in the repository; this tool never stages a build or cooks assets.
"""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def products():
    scene = json.loads((ROOT / "assets/scenes/courtyard.json").read_text(encoding="utf-8"))
    scene["entities"].append({"id": "game-session", "components": {
        "somnium.Name": {"version": 1, "data": {"value": "Partie"}},
        "somnium.Transform": {"version": 2, "data": {
            "position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}},
        "somnium.Hierarchy": {"version": 1, "data": {"parent": None}},
        "game.GameSession": {"version": 1, "data": {"screen": "title", "font": "fonts/noto/font.json",
            "controls": {"selected": 1, "armed": 0, "cancellation": 0, "repeatDirection": 0, "repeatSteps": 0}}}}})
    scene["entities"].sort(key=lambda entity: entity["id"])
    mapping = json.loads((ROOT / "assets/input/courtyard.json").read_text(encoding="utf-8"))
    for action in mapping["actions"]:
        if action["name"] == "Interact":
            action["bindings"].append({"source": "key", "control": "Return"})
    mapping["actions"] += [
        {"name": "UiPrevious", "bindings": [{"source": "key", "control": "Up"},
            {"source": "gamepadButton", "control": "Up"}]},
        {"name": "UiNext", "bindings": [{"source": "key", "control": "Down"},
            {"source": "gamepadButton", "control": "Down"}]},
        {"name": "UiClick", "bindings": [{"source": "mouseButton", "control": "Left"}]}]
    return {"scenes/title.json": scene, "input/title.json": mapping,
            "replays/title.json": {"version": 2, "events": []}}


def main():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    for name, value in products().items():
        path = ROOT / "assets" / name
        data = json.dumps(value, indent=2, ensure_ascii=False) + "\n"
        if args.verify:
            if path.read_text(encoding="utf-8") != data:
                raise RuntimeError(f"Title demo differs: {name}; explicit regeneration required")
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(data, encoding="utf-8", newline="\n")
    print("Title scene, input mapping and neutral replay verified")


if __name__ == "__main__":
    main()
