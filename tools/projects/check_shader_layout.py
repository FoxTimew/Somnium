"""Reject project shader substitutions that change the engine transfer contract.
The baseline is compiled from the same pinned generic source and toolchain.
"""
import argparse
import json
from pathlib import Path
import sys


def compare(baseline, candidate, role):
    before = json.loads(baseline.read_text(encoding='utf-8'))
    after = json.loads(candidate.read_text(encoding='utf-8'))
    if before != after:
        raise ValueError(f'Restart required: project shader {role} changes its binding/transfer layout')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', required=True, type=Path)
    parser.add_argument('--candidate', required=True, type=Path)
    parser.add_argument('--role', required=True)
    args = parser.parse_args()
    try:
        compare(args.baseline, args.candidate, args.role)
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
