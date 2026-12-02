"""Validate the versioned project contract without importing build or host code.
Paths stay project-relative on disk; only the caller supplies the engine location.
"""
from dataclasses import dataclass
import argparse
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
import tempfile

CONTRACT_VERSION = 1
LOCK_NAME = "somnium.lock.json"
SHADER_ROLES = {
    "model.vertex": ("vertex", "vsMain"),
    "model.skinned": ("vertex", "vsMain"),
    "model.lambert": ("fragment", "psMain"),
    "model.ambient": ("fragment", "psMain"),
    "ui.vertex": ("vertex", "vsMain"),
    "ui.fragment": ("fragment", "psMain"),
}


class ContractError(ValueError):
    """An invalid input, reported with its field or filesystem location."""


def fail(field, message):
    raise ContractError(f"{field}: {message}")


def read_json(path):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                fail(path, f"duplicate key {key!r}")
            result[key] = value
        return result
    try:
        return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique,
                          parse_constant=lambda value: fail(path, f"invalid number {value}"))
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise ContractError(f"{path}: {error}") from error


def fields(value, field, required, optional=()):
    if not isinstance(value, dict):
        fail(field, "expected an object")
    missing = set(required) - value.keys()
    unknown = value.keys() - set(required) - set(optional)
    if missing:
        fail(field, f"missing fields: {', '.join(sorted(missing))}")
    if unknown:
        fail(field, f"unknown fields: {', '.join(sorted(unknown))}")


def schema(value, field):
    if type(value) is not int or value != 1:
        fail(field, f"expected schema 1, provided {value!r}")


def string(value, field):
    if not isinstance(value, str) or not value or any(ord(char) < 32 for char in value):
        fail(field, "expected a nonempty string without control characters")
    return value


def identifier(value, field):
    string(value, field)
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_-]{0,62}", value):
        fail(field, "expected a portable identifier (letter, then letters/digits/_/-)")
    if value.upper() in {"CON", "PRN", "AUX", "NUL", *(f"COM{i}" for i in range(1, 10)),
                         *(f"LPT{i}" for i in range(1, 10))}:
        fail(field, "reserved Windows filename")
    return value


def array(value, field, *, nonempty=False):
    if not isinstance(value, list) or (nonempty and not value):
        fail(field, "expected a nonempty array" if nonempty else "expected an array")
    return value


def relative_path(root, value, field, *, directory=False):
    string(value, field)
    parts = value.split("/")
    if (PurePosixPath(value).is_absolute() or any(part in ("", ".", "..") for part in parts)
            or any(char in value for char in '\\:*?"<>|;$')
            or any(part.endswith((" ", ".")) for part in parts)):
        fail(field, f"expected a confined, portable relative path, provided {value!r}")
    path = root
    for part in parts:
        # Check actual spelling even on case-insensitive hosts, not only duplicates.
        try:
            names = [entry.name for entry in path.iterdir()]
        except OSError as error:
            fail(field, str(error))
        if part not in names:
            aliases = [name for name in names if name.casefold() == part.casefold()]
            fail(field, f"case alias for {aliases[0]!r}" if aliases else f"missing {value!r}")
        path /= part
        if path.is_symlink() or path.is_junction():
            # A project describes its own source tree, never ambient linked content.
            fail(field, f"symbolic link or junction in {value!r}")
    resolved = path.resolve()
    if not resolved.is_relative_to(root):
        fail(field, f"path escapes project: {value!r}")
    if not (resolved.is_dir() if directory else resolved.is_file()):
        fail(field, f"expected a {'directory' if directory else 'file'}: {value!r}")
    return resolved


def path_array(root, value, field, *, directory=False, nonempty=False):
    seen = set()
    for index, name in enumerate(array(value, field, nonempty=nonempty)):
        relative_path(root, name, f"{field}[{index}]", directory=directory)
        if name.casefold() in seen:
            fail(field, f"duplicate path {name!r}")
        seen.add(name.casefold())
    return value


@dataclass(frozen=True)
class Project:
    manifest: Path
    root: Path
    data: dict

    @property
    def assets(self):
        return self.root / self.data["assets_root"]


def load_project(manifest):
    manifest = Path(manifest).resolve()
    root, data = manifest.parent, read_json(manifest)
    fields(data, "project", ("schema", "id", "name", "executable", "version", "assets_root",
                             "scene", "input", "module", "tests", "fonts", "shaders", "export"))
    schema(data["schema"], "project.schema")
    identifier(data["id"], "project.id")
    identifier(data["executable"], "project.executable")
    string(data["name"], "project.name")
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9.-]+)?", string(data["version"], "project.version")):
        fail("project.version", "expected major.minor.patch with optional prerelease")
    assets = relative_path(root, data["assets_root"], "project.assets_root", directory=True)
    for key in ("scene", "input"):
        relative_path(assets, data[key], f"project.{key}")
        if not data[key].endswith(".json"):
            fail(f"project.{key}", "expected a JSON file")
    module = data["module"]
    fields(module, "project.module", ("sources", "include_dirs", "entry"), ("test_variants",))
    path_array(root, module["sources"], "project.module.sources", nonempty=True)
    path_array(root, module["include_dirs"], "project.module.include_dirs", directory=True)
    relative_path(root, module["entry"], "project.module.entry")
    if module["entry"].casefold() in {name.casefold() for name in module["sources"]}:
        fail("project.module.entry", "entry is compiled separately; do not repeat it in sources")
    for name in [*module["sources"], module["entry"]]:
        if not name.endswith(".cpp"):
            fail("project.module", f"expected a .cpp translation unit: {name!r}")
    variants = set()
    prefix = data['id'].upper().replace('-', '_') + '_TEST_'
    for index, variant in enumerate(array(module.get('test_variants', []), 'project.module.test_variants')):
        field = f'project.module.test_variants[{index}]'
        fields(variant, field, ('name', 'source_definitions', 'entry_definitions'))
        name = identifier(variant['name'], field + '.name').casefold()
        if name == 'game' or name in variants:
            fail(field, 'reserved or duplicate module publication name')
        variants.add(name)
        for role in ('source_definitions', 'entry_definitions'):
            definitions = variant[role]
            if not isinstance(definitions, dict):
                fail(field + '.' + role, 'expected a map of project test macros to integers')
            for key, value in definitions.items():
                if not re.fullmatch(re.escape(prefix) + r'[A-Z0-9_]+', key):
                    fail(field + '.' + role, f'test macros must use the {prefix} namespace')
                if type(value) is not int or not -(2**31) <= value < 2**31:
                    fail(field + '.' + role + '.' + key, 'expected a signed 32-bit integer')
        if set(variant['source_definitions']) & set(variant['entry_definitions']):
            fail(field, 'a macro cannot belong to both source and entry definitions')
    test_names = set()
    for index, test in enumerate(array(data["tests"], "project.tests")):
        field = f"project.tests[{index}]"
        fields(test, field, ("name",), ("sources", "include_dirs", "script"))
        name = identifier(test["name"], f"{field}.name").casefold()
        if name in test_names:
            fail(field, "duplicate test name")
        test_names.add(name)
        if ("sources" in test) == ("script" in test):
            fail(field, "declare either C++ sources or a Python scenario verification script")
        if "script" in test:
            relative_path(root, test["script"], f"{field}.script")
            if not test["script"].endswith(".py") or "include_dirs" in test:
                fail(field, "script tests require a .py file and no include directories")
            continue
        path_array(root, test["sources"], f"{field}.sources", nonempty=True)
        for source in test["sources"]:
            if not source.endswith(".cpp"):
                fail(f"{field}.sources", f"expected a .cpp translation unit: {source!r}")
        path_array(root, test.get("include_dirs", []), f"{field}.include_dirs", directory=True)
    font_names = set()
    for index, font in enumerate(array(data["fonts"], "project.fonts", nonempty=True)):
        field = f"project.fonts[{index}]"
        fields(font, field, ("id", "source", "charset", "license"))
        name = identifier(font["id"], f"{field}.id").casefold()
        if name in font_names:
            fail(field, "duplicate font output")
        font_names.add(name)
        for key in ("source", "charset", "license"):
            relative_path(root, font[key], f"{field}.{key}")
        if PurePosixPath(font["license"]).name.casefold() in {'font.json', *(f'atlas-{scale}.r8' for scale in range(1, 5))}:
            fail(f"{field}.license", "license name collides with a generated font product")
    roles = set()
    for index, shader in enumerate(array(data["shaders"], "project.shaders")):
        field = f"project.shaders[{index}]"
        fields(shader, field, ("role", "source", "stage", "entrypoint", "include_dirs"))
        role = string(shader["role"], f"{field}.role")
        if role not in SHADER_ROLES or role in roles:
            fail(f"{field}.role", "unknown or duplicate shader role")
        roles.add(role)
        if (shader["stage"], shader["entrypoint"]) != SHADER_ROLES[role]:
            fail(field, f"role {role} requires stage/entrypoint {SHADER_ROLES[role]}")
        relative_path(root, shader["source"], f"{field}.source")
        if not shader["source"].endswith(".hlsl"):
            fail(f"{field}.source", "expected HLSL source")
        path_array(root, shader["include_dirs"], f"{field}.include_dirs", directory=True)
    fields(data["export"], "project.export", ("assets",))
    exported = path_array(assets, data["export"]["assets"], "project.export.assets", nonempty=True)
    for name in exported:
        if name.split("/")[0].casefold() in {"shaders", "fonts"}:
            fail("project.export.assets", "shaders/fonts are reserved generated namespaces")
    if not {data["scene"], data["input"]}.issubset(exported):
        fail("project.export.assets", "must include the initial scene and input mapping")
    return Project(manifest, root, data)


def git(engine, *arguments):
    result = subprocess.run(["git", "-C", str(engine), *arguments], capture_output=True,
                            text=True, encoding="utf-8", errors="replace", check=False)
    if result.returncode:
        fail(engine, f"git {' '.join(arguments)}: {result.stderr.strip()}")
    return result.stdout.strip()


@dataclass(frozen=True)
class EngineIdentity:
    sha: str
    contract: int
    dirty: bool


def engine_identity(engine):
    engine = Path(engine).resolve()
    if Path(git(engine, "rev-parse", "--show-toplevel")).resolve() != engine:
        fail(engine, "the supplied engine must be the root of its Git checkout")
    metadata = read_json(engine / "cmake/project/contract.json")
    fields(metadata, "engine contract", ("version",))
    if type(metadata["version"]) is not int or metadata["version"] < 1:
        fail("engine contract.version", "expected a positive integer")
    return EngineIdentity(git(engine, "rev-parse", "HEAD"), metadata["version"],
                          bool(git(engine, "status", "--porcelain", "--untracked-files=normal")))


def is_internal(project, engine):
    engine = Path(engine).resolve()
    examples = (engine / "examples").resolve()
    if not examples.is_relative_to(engine):
        fail("engine.examples", "examples tree must remain inside the engine checkout")
    return project.root.is_relative_to(examples) and project.root != examples


def verify_lock(project, engine):
    lock = read_json(project.root / LOCK_NAME)
    fields(lock, "lock", ("schema", "contract", "mode"), ("sha",))
    schema(lock["schema"], "lock.schema")
    identity = engine_identity(engine)
    if type(lock["contract"]) is not int or lock["contract"] != identity.contract:
        fail("lock.contract", f"expected {lock['contract']!r}, supplied engine has {identity.contract}; run upgrade explicitly")
    if identity.contract != CONTRACT_VERSION:
        fail("tool contract", f"expected {CONTRACT_VERSION}, supplied engine has {identity.contract}")
    if lock["mode"] == "workspace":
        if "sha" in lock:
            fail("lock.sha", "workspace mode must not contain a commit")
        if not is_internal(project, engine):
            fail("lock.mode", "workspace lock requires this engine's examples tree; run upgrade explicitly")
    elif lock["mode"] == "commit":
        if not isinstance(lock.get("sha"), str) or not re.fullmatch(r"[0-9a-f]{40}", lock["sha"]):
            fail("lock.sha", "expected a full 40-character commit SHA")
        if is_internal(project, engine):
            fail("lock.mode", "internal example requires workspace mode; run upgrade explicitly")
        if lock["sha"] != identity.sha:
            fail("lock.sha", f"expected {lock['sha']}, supplied {identity.sha}; run upgrade explicitly")
        if identity.dirty:
            fail("engine", "external project requires a clean engine checkout; tracked or untracked changes found")
    else:
        fail("lock.mode", f"unknown mode {lock['mode']!r}")
    return identity


def atomic_json(path, value):
    """Replace in the same directory; an unsuccessful replacement preserves the old lock."""
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", newline="\n",
                                         dir=path.parent, prefix=f".{path.name}.", delete=False) as output:
            temporary = Path(output.name)
            json.dump(value, output, ensure_ascii=False, indent=2)
            output.write("\n")
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, path)
    except OSError as error:
        raise ContractError(f"{path}: atomic write failed: {error}") from error
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def upgrade_lock(project, engine):
    identity = engine_identity(engine)
    if identity.contract != CONTRACT_VERSION:
        fail("tool contract", f"expected {CONTRACT_VERSION}, supplied engine has {identity.contract}")
    internal = is_internal(project, engine)
    if identity.dirty and not internal:
        fail("engine", "upgrade requires a clean engine checkout for an external project")
    lock = dict(schema=1, contract=identity.contract, mode="workspace" if internal else "commit")
    if not internal:
        lock["sha"] = identity.sha
    atomic_json(project.root / LOCK_NAME, lock)
    return identity


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--engine", required=True, type=Path)
    parser.add_argument("--upgrade-lock", action="store_true",
                        help="explicitly rewrite the lock against the supplied engine")
    args = parser.parse_args()
    try:
        project = load_project(args.manifest)
        identity = (upgrade_lock if args.upgrade_lock else verify_lock)(project, args.engine)
        if identity.dirty:
            print("Warning: internal example uses a modified engine tree; its HEAD alone does not identify this build",
                  file=sys.stderr)
        print(json.dumps(dict(project=project.data["id"], engine_sha=identity.sha,
                              contract=identity.contract, dirty=identity.dirty)))
    except (ContractError, OSError) as error:
        print(f"Somnium project: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
