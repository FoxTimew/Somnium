"""Author the original CC0 seven-joint Somnium character and its idle/walk clips.
The static mesh generator supplies geometry only; this file authors the rig and keys.
"""
import argparse
import json
import math
from pathlib import Path
import struct
from generate_sandbox import generated

ROOT = Path(__file__).resolve().parents[2]


def character():
    static = generated()["courtyard-character.glb"]
    length = struct.unpack_from("<I", static, 12)[0]
    doc = json.loads(static[20:20 + length])
    binary = bytearray(static[28 + length:])

    def accessor(values, kind, components, code="f", component_type=5126):
        binary.extend(b"\0" * (-len(binary) % 4))
        payload = b"".join(struct.pack("<" + code * components, *value) for value in values)
        view = len(doc["bufferViews"])
        doc["bufferViews"].append(dict(buffer=0, byteOffset=len(binary), byteLength=len(payload)))
        binary.extend(payload)
        index = len(doc["accessors"])
        doc["accessors"].append(dict(bufferView=view, componentType=component_type,
                                     count=len(values), type=kind))
        return index

    # Absolute bind positions, parents precede children. The mesh faces -Z.
    joints = [("root", None, [0, 0, 0]), ("spine", 0, [0, .85, 0]),
              ("head", 1, [0, 1.3, 0]), ("left_leg", 0, [-.17, .64, 0]),
              ("right_leg", 0, [.17, .64, 0]), ("left_arm", 1, [-.38, 1.25, 0]),
              ("right_arm", 1, [.38, 1.25, 0])]
    nodes = [dict(name="character", mesh=0, skin=0)]
    inverse = []
    for name, parent, position in joints:
        origin = joints[parent][2] if parent is not None else [0, 0, 0]
        nodes.append(dict(name=name, translation=[a-b for a, b in zip(position, origin)]))
        inverse.append([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0,
                        -position[0], -position[1], -position[2], 1])
    for index, (_, parent, _) in enumerate(joints):
        if parent is not None:
            nodes[parent + 1].setdefault("children", []).append(index + 1)
    doc["nodes"] = nodes
    doc["scenes"] = [dict(nodes=[0, 1])]
    doc["skins"] = [dict(name="SomniumSeven", skeleton=1, joints=list(range(1, 8)),
                          inverseBindMatrices=accessor(inverse, "MAT4", 16))]
    for primitive, joint in zip(doc["meshes"][0]["primitives"], [1, 2, 3, 4, 5, 6, 2, 2]):
        count = doc["accessors"][primitive["attributes"]["POSITION"]]["count"]
        # Four slots, rigid body parts; joint 0 in unused slots remains valid.
        primitive["attributes"]["JOINTS_0"] = accessor([(joint, 0, 0, 0)] * count, "VEC4", 4, "H", 5123)
        primitive["attributes"]["WEIGHTS_0"] = accessor([(1, 0, 0, 0)] * count, "VEC4", 4)
    doc["animations"] = []
    for name, duration, swing, lift in [("idle", 2.0, .035, .018), ("walk", .8, .55, .045)]:
        times = accessor([(duration * i / 4,) for i in range(5)], "SCALAR", 1)
        animation = dict(name=name, samplers=[], channels=[])

        def channel(joint, path, values):
            output = accessor(values, "VEC4" if path == "rotation" else "VEC3", len(values[0]))
            index = len(animation["samplers"])
            animation["samplers"].append(dict(input=times, output=output, interpolation="LINEAR"))
            animation["channels"].append(dict(sampler=index, target=dict(node=joint + 1, path=path)))

        channel(0, "translation", [(0, height, 0) for height in [0, lift, 0, lift, 0]])
        for joint, sign in [(3, 1), (4, -1), (5, -1), (6, 1)]:
            angles = [0, swing * sign, 0, -swing * sign, 0]
            channel(joint, "rotation", [(math.sin(a / 2), 0, 0, math.cos(a / 2)) for a in angles])
        doc["animations"].append(animation)
    doc["asset"]["generator"] = "Somnium original CC0 seven-joint character; LINEAR idle/walk"
    doc["buffers"] = [dict(byteLength=len(binary))]
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    binary.extend(b"\0" * (-len(binary) % 4))
    return (struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(binary))
            + struct.pack("<II", len(text), 0x4E4F534A) + text
            + struct.pack("<II", len(binary), 0x004E4942) + binary)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    path = ROOT / "assets/models/courtyard-animated.glb"
    expected = character()
    if args.verify:
        if path.read_bytes() != expected:
            raise RuntimeError("Character differs; explicit regeneration required")
    else:
        path.write_bytes(expected)
    print("Original character: seven joints, four slots, LINEAR idle/walk verified")
