"""Author original level models, neutral replays and editor commands reproducibly.
The final scene is saved by the real editor, never synthesized by this script.
"""
import argparse
import copy
import json
from pathlib import Path
from generate_sandbox import model

ROOT = Path(__file__).resolve().parents[2]


def encoded(value):
    return (json.dumps(value, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def mapping():
    old = json.loads((ROOT / "assets/input/title.json").read_text(encoding="utf-8"))
    game = json.loads((ROOT / "assets/input/courtyard.json").read_text(encoding="utf-8"))
    pause = {"name": "Pause", "bindings": [{"source": "key", "control": "Escape"},
             {"source": "gamepadButton", "control": "Start"}]}
    menus = [copy.deepcopy(action) for action in old["actions"]
             if action["name"] in {"Interact", "UiPrevious", "UiNext", "UiClick"}]
    next(action for action in menus if action["name"] == "Interact")["bindings"] = [
        {"source": "key", "control": "Return"}, {"source": "gamepadButton", "control": "South"}]
    return {"version": 2, "actions": [{"name": action["name"]} for action in old["actions"]] + [{"name": "Pause"}],
            "axes": [{"name": axis["name"], "mode": axis["mode"]} for axis in old["axes"]],
            "contexts": [{"name": "Menu", "actions": menus + [pause], "axes": []},
                         {"name": "Game", "actions": game["actions"] + [pause],
                          "axes": [{"name": axis["name"], "bindings": axis["bindings"]}
                                   for axis in game["axes"]]}]}


def cue(sound, gain):
    return {"sound": "audio/" + sound, "gain": gain, "minDistance": 2, "maxDistance": 24}


def editor_commands():
    commands = []
    source = json.loads((ROOT / "assets/scenes/courtyard.json").read_text(encoding="utf-8"))
    def command(op, **values):
        commands.append({"step": 0, "command": {"op": op, **values}})
    def create(identity, parent=""):
        command("create", id=identity, name=identity.replace("-", " "), parent=parent)
    def component(identity, name, data, op="add"):
        command(op, id=identity, component=name, data=data)
    def pose(identity, position, scale=(1, 1, 1)):
        component(identity, "somnium.Transform", {"position": list(position), "rotation": [0, 0, 0, 1],
                  "scale": list(scale)}, "set")
    def mesh(identity, path, parent, position=(0, 0, 0), scale=(1, 1, 1)):
        create(identity, parent)
        pose(identity, position, scale)
        component(identity, "somnium.MeshRenderer", {"model": path})
    for identity, position, half in [
            ("room-side-west", [-10.2, 1.5, 0], [.2, 1.5, 8.2]),
            ("room-side-east", [10.2, 1.5, 0], [.2, 1.5, 8.2]),
            ("room-front", [0, 1.5, 8], [10, 1.5, .2]),
            ("room-divider", [2.5, 1.5, -5], [.2, 1.5, 2.8])]:
        create(identity)
        pose(identity, position)
        component(identity, "game.AabbCollider", {"center": [0, 0, 0], "halfExtent": half})
        mesh(identity + "-visual", "models/courtyard-wall.glb", identity, scale=[2*x for x in half])
    component("door-east", "game.LockedDoor", {"requiresKey": True})
    create("key")
    pose("key", [0, 1, -5.3])
    mesh("key-visual", "models/playable-key.glb", "key")
    component("key", "game.KeyPickup", {"trigger": {"center": [0, 0, 0], "halfExtent": [1, 1, 1]},
              "visual": "key-visual", "collected": False, "pickupSound": cue("key-pickup.wav", .55)})
    create("exit")
    pose("exit", [5, 1, -6.5])
    component("exit", "somnium.MeshRenderer", {"model": "models/playable-exit.glb"})
    component("exit", "game.ExitTrigger", {"trigger": {"center": [0, 0, 0], "halfExtent": [.8, 1, 1]},
              "door": "door-east"})
    create("game-session")
    component("game-session", "game.GameSession", {"screen": "title", "font": "fonts/noto/font.json",
              "controls": {"selected": 1, "armed": 0, "cancellation": 0, "repeatDirection": 0, "repeatSteps": 0},
              "elapsedSteps": 0, "keyOwned": False, "navigationSound": cue("ui-navigate.wav", .5),
              "activationSound": cue("ui-confirm.wav", .5), "refusalSound": cue("ui-refuse.wav", .5)})
    camera = copy.deepcopy(next(entity for entity in source["entities"] if entity["id"] == "camera")
                           ["components"]["game.FollowCamera"]["data"])
    camera["orbit"]["yawRadians"] = camera["resetOrbit"]["yawRadians"] = 0
    # The initial view must clear the entrance wall and show the whole character.
    camera["orbit"]["pitchRadians"] = camera["resetOrbit"]["pitchRadians"] = .75
    camera["posed"] = False
    component("camera", "game.FollowCamera", camera, "set")
    commands.append({"step": 1, "command": {"op": "save"}})
    return {"version": 1, "commands": commands}


def replay(pad):
    events = []
    def button(step, key, control, down):
        events.append({"step": step, "kind": "gamepadButton" if pad else "key",
                       "control": control if pad else key, "down": down, **({"device": 1} if pad else {})})
    def press(step, key, control):
        button(step, key, control, True)
        button(step + 1, key, control, False)
    def move(step, count, key, axis, value):
        if pad:
            events.extend({"step": at, "kind": "gamepadAxis", "device": 1, "control": axis, "value": amount}
                          for at, amount in [(step, value), (step + count, 0)])
        else:
            button(step, key, "", True)
            button(step + count, key, "", False)
    if pad:
        events.append({"step": 0, "kind": "gamepadConnected", "device": 1})
    press(5, "Return", "South")
    move(10, 100, "D", "LeftX", 32767)
    move(115, 90, "W", "LeftY", -32768)
    press(210, "E", "South")
    move(215, 40, "W", "LeftY", -32768)
    move(260, 20, "S", "LeftY", 32767)
    move(285, 100, "A", "LeftX", -32768)
    press(390, "E", "South")
    move(455, 80, "W", "LeftY", -32768)
    press(540, "E", "South")
    press(545, "Escape", "Start")
    press(548, "Down", "Down")
    press(550, "Up", "Up")
    if pad:
        press(665, "Return", "South")
    else:
        events.append({"step": 664, "kind": "pointer", "x": 640, "y": 350,
                       "width": 1280, "height": 720, "present": True})
        events.extend({"step": at, "kind": "mouseButton", "control": "Left", "down": down}
                      for at, down in [(664, True), (665, False)])
        events.append({"step": 666, "kind": "pointer", "x": 0, "y": 0,
                       "width": 1280, "height": 720, "present": False})
    move(675, 90, "S", "LeftY", 32767)
    move(770, 100, "D", "LeftX", 32767)
    move(875, 20, "W", "LeftY", -32768)
    press(900, "E", "South")
    move(965, 110, "W", "LeftY", -32768)
    press(1090, "Return", "South")
    if pad:
        events.extend({"step": at, "kind": "gamepadAxis", "device": 1, "control": "RightX", "value": value}
                      for at, value in [(1092, 12000), (1093, 0)])
    else:
        events.extend([{"step": 1092, "kind": "mouseButton", "control": "Right", "down": True},
                       {"step": 1093, "kind": "mouseMotion", "x": 15, "y": -5},
                       {"step": 1094, "kind": "mouseButton", "control": "Right", "down": False}])
    press(1094, "R", "North")
    press(1095, "Escape", "Start")
    press(1097, "Down", "Down")
    press(1099, "Down", "Down")
    press(1101, "Return", "South")
    press(1105, "Return", "South")
    press(1110, "Escape", "Start")
    press(1112, "Down", "Down")
    press(1114, "Down", "Down")
    press(1116, "Return", "South")
    press(1119, "Down", "Down")
    press(1121, "Return", "South")
    return {"version": 2, "events": sorted(events, key=lambda event: event["step"])}


def products():
    gold, green = [1, .62, .035, 1], [.04, .8, .3, 1]
    key = [([0, .2, 0], [.5, .14, .14], gold), ([0, -.2, 0], [.5, .14, .14], gold),
           ([-.18, 0, 0], [.14, .4, .14], gold), ([.18, 0, 0], [.14, .4, .14], gold),
           ([0, -.55, 0], [.14, .7, .14], gold), ([.14, -.75, 0], [.3, .12, .14], gold)]
    exit_parts = [([-1, 0, 0], [.18, 2.2, .18], green), ([1, 0, 0], [.18, 2.2, .18], green),
                  ([0, 1, 0], [2, .2, .18], green), ([0, -.96, 0], [2, .08, 1.5], green)]
    courtyard = json.loads((ROOT / "assets/scenes/courtyard.json").read_text(encoding="utf-8"))
    paths = {"scenes/playable.json", "input/playable.json", "LICENSES.md",
             "models/playable-key.glb", "models/playable-exit.glb",
             "audio/ui-navigate.wav", "audio/ui-confirm.wav", "audio/ui-refuse.wav", "audio/key-pickup.wav"}
    def references(value):
        if isinstance(value, dict):
            for name, child in value.items():
                if name in {"model", "sound"} and isinstance(child, str) and child:
                    paths.add(child)
                else:
                    references(child)
        elif isinstance(value, list):
            for child in value:
                references(child)
    references(courtyard)
    return {"assets/models/playable-key.glb": model(key), "assets/models/playable-exit.glb": model(exit_parts),
            "assets/playable_manifest.json": encoded({"version": 1, "files": sorted(paths)}),
            "assets/input/playable.json": encoded(mapping()),
            "assets/replays/build-playable.json": encoded(editor_commands()),
            "assets/replays/playable-keyboard.json": encoded(replay(False)),
            "assets/replays/playable-gamepad.json": encoded(replay(True))}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    for name, value in products().items():
        path = ROOT / name
        if args.verify:
            actual = path.read_bytes()
            if name.endswith(".json"):
                actual = actual.replace(b"\r\n", b"\n")
            if actual != value:
                raise RuntimeError(f"Playable source differs: {name}; explicit regeneration required")
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(value)
    print("Original playable models, input and neutral/editor replays verified")


if __name__ == "__main__":
    main()
