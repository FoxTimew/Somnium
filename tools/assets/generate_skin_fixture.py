"""Author the analytic 85-joint import fixture independently of engine rendering.
Four equal influences translate the quad by t/2, including the last legal joint.
"""
import argparse
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[2]


def generated():
    scene = json.loads((ROOT / "engine/renderer/tests/skinning_scene.json").read_text())
    joint_count = scene["joint_count"]
    binary, views, accessors = bytearray(), [], []

    def accessor(values, kind, code="f", component_type=5126):
        binary.extend(b"\0" * (-len(binary) % 4))
        payload = b"".join(struct.pack("<" + code * len(value), *value) for value in values)
        view = len(views)
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(payload)))
        binary.extend(payload)
        accessors.append(dict(bufferView=view, componentType=component_type, count=len(values), type=kind))
        return len(accessors) - 1

    position = accessor(scene["positions"], "VEC3")
    accessors[position].update(min=[min(p[i] for p in scene["positions"]) for i in range(3)],
                               max=[max(p[i] for p in scene["positions"]) for i in range(3)])
    attributes = dict(POSITION=position, NORMAL=accessor([scene["normal"]] * 4, "VEC3"),
                      TEXCOORD_0=accessor([(0, 1), (1, 1), (1, 0), (0, 0)], "VEC2"),
                      JOINTS_0=accessor([scene["joints"]] * 4, "VEC4", "H", 5123),
                      WEIGHTS_0=accessor([scene["weights"]] * 4, "VEC4"))
    indices = accessor([(i,) for i in [0, 1, 2, 0, 2, 3]], "SCALAR", "H", 5123)
    identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
    inverse = accessor([identity] * joint_count, "MAT4")
    times = accessor([(0,), (1,)], "SCALAR")
    samplers, channels = [], []
    for joint, speed in list(zip(scene["joints"], scene["translation_speeds"]))[1:]:
        samplers.append(dict(input=times, output=accessor([(0, 0, 0), (speed, 0, 0)], "VEC3"), interpolation="LINEAR"))
        channels.append(dict(sampler=len(samplers) - 1, target=dict(node=joint, path="translation")))
    samplers.append(dict(input=times, output=accessor([scene["normal_scale"]] * 2, "VEC3"), interpolation="LINEAR"))
    channels.append(dict(sampler=len(samplers) - 1, target=dict(node=scene["normal_scale_joint"], path="scale")))
    single_time = accessor([(0,)], "SCALAR")
    singular = dict(name="singular", samplers=[dict(input=single_time,
        output=accessor([scene["singular_scale"]], "VEC3"), interpolation="STEP")],
        channels=[dict(sampler=0, target=dict(node=scene["normal_scale_joint"], path="scale"))])
    document = dict(asset=dict(version="2.0", generator="Somnium analytic affine skin; original CC0"),
        buffers=[dict(uri="skin.bin", byteLength=len(binary))], bufferViews=views, accessors=accessors,
        nodes=[dict(name=f"joint{i}") for i in range(joint_count)] + [dict(mesh=0, skin=0, translation=[9, 8, 7])],
        skins=[dict(skeleton=0, joints=list(range(joint_count)), inverseBindMatrices=inverse)],
        animations=[dict(name="translate", samplers=samplers, channels=channels), singular],
        materials=[dict(pbrMetallicRoughness=dict(baseColorFactor=[1, 0, 0, 1]))],
        meshes=[dict(primitives=[dict(attributes=attributes, indices=indices, material=0, mode=4)])],
        scenes=[dict(nodes=[0, joint_count])], scene=0)
    document["nodes"][0]["children"] = list(range(1, joint_count))
    return {"skin.gltf": (json.dumps(document, indent=2) + "\n").encode(), "skin.bin": bytes(binary)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-regeneration", action="store_true")
    args = parser.parse_args()
    for name, data in generated().items():
        path = ROOT / "engine/assets/tests/fixtures" / name
        if args.verify:
            actual = path.read_bytes()
            if name.endswith(".gltf"):
                actual = actual.replace(b"\r\n", b"\n")
            if actual != data:
                raise RuntimeError(f"Fixture differs: {name}; explicit regeneration required")
        else:
            path.write_bytes(data)
    print("Analytic 85-joint source verified")
