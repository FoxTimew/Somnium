"""Copy a validated stage and its explicit products under the player's logical name.
Program publication still happens atomically after all selected stages validate.
"""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'shaders'))
from publish import atomic_write, stage_files


def copy_stage(source, output, manifest_name):
    _, files = stage_files(source)
    if Path(manifest_name).name != manifest_name or not manifest_name.endswith('.json'):
        raise ValueError('Unsafe logical stage manifest')
    for name, content in files.items():
        if name != source.name:
            atomic_write(output / name, content)
    atomic_write(output / manifest_name, files[source.name])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--manifest-name', required=True)
    args = parser.parse_args()
    copy_stage(args.source, args.output, args.manifest_name)
