"""Install target-scoped public header trees, preserving include precedence.
Only the first file on a target's compiler search path is visible in that bucket.
"""
from pathlib import Path
import shutil
import sys


def install(lists, destination):
    for listing in sorted(lists.glob("*.txt")):
        output = destination / listing.stem
        output.mkdir(parents=True, exist_ok=True)
        copied = set()
        for line in listing.read_text(encoding="utf-8").splitlines():
            if not line:
                continue
            root = Path(line)
            if not root.is_dir():
                raise RuntimeError(f"Header root missing: {root}")
            for source in sorted(root.rglob("*")):
                if source.is_file() and source.suffix in {".h", ".hpp", ".inl", ".ipp"}:
                    relative = source.relative_to(root)
                    target = output / relative
                    if relative not in copied:
                        target.parent.mkdir(parents=True, exist_ok=True)
                        shutil.copyfile(source, target)
                        copied.add(relative)


if __name__ == "__main__":
    install(Path(sys.argv[1]), Path(sys.argv[2]))
