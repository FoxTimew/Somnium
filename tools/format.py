# Formats or verifies only project C/C++ sources, never dependency caches.
# Pass --check in CI; use the same clang-format major version on all hosts.
from pathlib import Path
import argparse
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("--check", action="store_true")
parser.add_argument("--clang-format", default="clang-format")
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
listed = subprocess.check_output(["git", "-C", str(root), "ls-files", "-z", "--cached",
                                  "--others", "--exclude-standard"], encoding="utf-8")
paths = sorted({str(root / name) for name in listed.split("\0") if name
                and Path(name).parts[0] in {"engine", "game", "sandbox", "tools", "templates", "examples"}
                and Path(name).suffix in {".hpp", ".cpp", ".h", ".c", ".mm"}
                and (root / name).is_file()})
flags = ["--dry-run", "--Werror"] if args.check else ["-i"]
subprocess.run([args.clang_format, *flags, *paths], check=True)
