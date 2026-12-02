# Selects owned compilation units from compiler depfiles ingested by Ninja.
# Full checkpoint analysis and changed-header analysis share the same clang-tidy invocation.
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
import argparse
import json
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
OWNED = {"engine", "game", "sandbox", "tools", "examples"}


def owned_entries(database, root):
    root = root.resolve()
    entries = []
    for entry in database:
        source = (Path(entry["directory"]) / entry["file"]).resolve()
        if source.is_relative_to(root) and source.relative_to(root).parts[0] in OWNED:
            entries.append((source, entry))
    if not entries:
        raise RuntimeError("No Somnium translation unit found in the compilation database")
    return entries


def ninja_dependencies(text, build, targets=None):
    """Ninja preserves paths with spaces and reports whether the stored depfile is current."""
    records = {}
    target, count, valid, paths = None, 0, False, []

    def finish():
        if target is not None and (targets is None or target in targets):
            if target in records:
                raise RuntimeError(f"Duplicate Ninja dependency record: {target}")
            records[target] = (valid and len(paths) == count, set(paths))

    for line in text.splitlines():
        match = re.fullmatch(r"(.+): #deps (\d+), deps mtime \d+ \((VALID|STALE)\)", line)
        if match:
            finish()
            target = (build / match[1]).resolve()
            count, valid, paths = int(match[2]), match[3] == "VALID", []
        elif target is not None and line.startswith("    "):
            paths.append((build / line[4:]).resolve())
        elif line.strip():
            raise RuntimeError(f"Unrecognized Ninja dependency record: {line}")
    finish()
    return records


def source_dependencies(entries, records):
    dependencies = {}
    for source, entry in entries:
        if "output" not in entry:
            raise RuntimeError(f"Compilation database has no object output for {source}")
        target = (Path(entry["directory"]) / entry["output"]).resolve()
        valid, paths = records.get(target, (False, set()))
        if not valid or not target.is_file():
            raise RuntimeError(f"Missing/stale compiler dependencies for {target}; build before tidy")
        # A source may be compiled with several game-module definitions. Union the
        # depfiles so a header from any variant selects it; clang-tidy keeps the full DB.
        # MSVC /showIncludes lists only headers (possibly none); the source is
        # the compilation command's explicit input, unlike Clang's depfile entry.
        dependencies.setdefault(source, {source}).update(paths)
    return dependencies


def affected_sources(dependencies, changed):
    return {source: sorted(paths & changed) for source, paths in dependencies.items() if paths & changed}


def git(root, *arguments):
    return subprocess.check_output(["git", "-C", str(root), *arguments]).decode("utf-8")


def changed_files(root, base_ref):
    head = git(root, "rev-parse", "--verify", "HEAD").strip()
    base = git(root, "rev-parse", "--verify", "--end-of-options", base_ref + "^{commit}").strip()
    # On a push of main, origin/main already names HEAD. Compare the merge's first
    # parent rather than silently selecting nothing after publishing a validated phase.
    if base == head:
        base = git(root, "rev-parse", "--verify", "HEAD^1").strip()
    tracked = git(root, "diff", "--name-only", "--no-renames", "-z", base, "--")
    untracked = git(root, "ls-files", "--others", "--exclude-standard", "-z")
    changed = {path for path in (tracked + untracked).split("\0") if path}
    removed = set(git(root, "diff", "--name-only", "--no-renames", "--diff-filter=D", "-z", base, "--").split("\0")) - {""}
    return base, head, changed, removed


def full_reason(root, base, changed, removed, version):
    if any(Path(path).name == ".clang-tidy" for path in changed):
        return "clang-tidy configuration changed"
    previous = json.loads(git(root, "show", base + ":tools/ci/toolchain.json"))
    current = json.loads((root / "tools/ci/toolchain.json").read_text(encoding="utf-8"))
    key = "clang_linux" if sys.platform.startswith("linux") else "clang_tidy_windows"
    if previous[key] != current[key] or version != previous[key]:
        return "clang-tidy version changed"
    # Current depfiles cannot identify users of a removed header whose include was
    # resolved elsewhere after rebuilding. Never infer an empty impact in that case.
    if any(Path(path).suffix.lower() in {".h", ".hh", ".hpp", ".hxx", ".inl", ".inc"} for path in removed):
        return "removed header; previous include graph unavailable"
    return None


def selection(root, build, scope, base_ref, tool_version, ninja):
    database = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    entries = owned_entries(database, root)
    sources = {source for source, _ in entries}
    report = {"version": 1, "status": "selected", "requested_scope": scope,
              "scope": scope, "tool_version": tool_version, "source_count": len(sources),
              "object_count": len(entries), "base_ref": base_ref}
    selected = {source: [] for source in sources}
    if scope == "changed":
        base, head, changed, removed = changed_files(root, base_ref)
        reason = full_reason(root, base, changed, removed, tool_version)
        report.update(base_commit=base, head=head, changed_files=sorted(changed), reason=reason)
        if reason:
            report["scope"] = "full"
        else:
            text = subprocess.check_output([ninja, "-C", str(build), "-t", "deps"], text=True, encoding="utf-8")
            targets = {(Path(entry["directory"]) / entry["output"]).resolve() for _, entry in entries}
            # Custom shader commands also publish depfiles, sometimes through both
            # absolute and relative output aliases. Only compilation objects matter.
            dependencies = source_dependencies(entries, ninja_dependencies(text, build, targets))
            selected = affected_sources(dependencies, {(root / path).resolve() for path in changed})
    report["selected"] = [source.relative_to(root).as_posix() for source in sorted(selected)]
    report["selected_count"] = len(selected)
    report["causes"] = {source.relative_to(root).as_posix(): [path.relative_to(root).as_posix() for path in paths]
                        for source, paths in sorted(selected.items())}
    return report, sorted(selected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build/debug"))
    parser.add_argument("--tool", default="clang-tidy-18")
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--scope", choices=["full", "changed"], default="full")
    parser.add_argument("--base-ref", default="origin/main")
    parser.add_argument("--ninja", default="ninja")
    parser.add_argument("--report", type=Path)
    parser.add_argument("--select-only", action="store_true")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    version = subprocess.check_output([args.tool, "--version"], text=True)
    match = re.search(r"version (18\.\d+\.\d+)", version)
    if not match:
        raise RuntimeError("clang-tidy major version 18 is required")
    build = args.build.resolve()
    report, sources = selection(ROOT, build, args.scope, args.base_ref, match[1], args.ninja)
    reports = build / "clang-tidy"
    reports.mkdir(exist_ok=True)
    destination = args.report or reports / "selection.json"
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"clang-tidy {match[1]}: {report['scope']}, {len(sources)}/{report['source_count']} sources; "
          f"reason={report.get('reason')}; selection={destination}", flush=True)
    if args.select_only:
        return 0

    def check(path):
        fixes = reports / ("_".join(path.relative_to(ROOT).parts) + ".yaml")
        result = subprocess.run([args.tool, str(path), "-p", str(build),
                                 f"--export-fixes={fixes}", "--quiet"], capture_output=True, text=True)
        fixes.with_suffix(".log").write_text(result.stdout + result.stderr, encoding="utf-8")
        return path, result

    failed = []
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        for future in as_completed([executor.submit(check, path) for path in sources]):
            path, result = future.result()
            print(f"{'FAIL' if result.returncode else 'OK'} {path.relative_to(ROOT)}", flush=True)
            if result.returncode:
                print(result.stdout + result.stderr, flush=True)
                failed.append(path.relative_to(ROOT).as_posix())
    report.update(status="failure" if failed else "validated", failed=sorted(failed))
    destination.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return 1 if failed else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(f"clang-tidy: {error}")
