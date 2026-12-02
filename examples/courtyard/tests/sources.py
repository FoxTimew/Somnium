"""Verify the project's authored source assets without using a renderer or private engine API.
The host test contract supplies standard arguments; generation remains explicit.
"""
import argparse
from pathlib import Path
import subprocess
import sys

parser = argparse.ArgumentParser()
for name in ('host', 'assets', 'products', 'output', 'iteration', 'modules'):
    parser.add_argument('--' + name)
parser.parse_args()
root = Path(__file__).resolve().parents[1]
for name in ['sandbox', 'character', 'audio', 'title', 'playable']:
    subprocess.run([sys.executable, root / 'tools/assets' / ('generate_' + name + '.py'), '--verify'], check=True)

subprocess.run([sys.executable, root / "tests/test_shipping_rules.py"], check=True)
