# Checks project includes against the approved module graph.
# Public headers must remain free of SDL and logging implementation types.
from pathlib import Path
import re
import sys

root = Path(sys.argv[1]).resolve()
allowed = {
    "core": set(),
    "platform": {"core"},
    "gpu": {"core", "platform"},
    "platform_imgui": {"core", "platform"},
    "gpu_imgui": {"core", "gpu"},
    "renderer": {"core", "gpu"},
    "assets": {"core"},
    "audio": {"core", "assets"},
    "scene": {"core", "assets"},
    "input": {"core"},
    "ui": {"core", "input", "assets"},
    "debug_ui": {"core", "scene", "input", "platform_imgui", "gpu_imgui"},
    "runtime": {"core", "platform", "gpu", "renderer", "assets", "audio", "scene", "input", "ui", "debug_ui"},
}
errors = []
for module, dependencies in allowed.items():
    integration = module in {"platform_imgui", "gpu_imgui"}
    source_root = root / "engine" / (module.removesuffix("_imgui") if integration else module)
    if integration:
        source_root /= "integration"
    for path in source_root.rglob("*"):
        if path.suffix not in {".hpp", ".cpp", ".h", ".c"}:
            continue
        if module in {"platform", "gpu"} and path.relative_to(source_root).parts[0] == "integration":
            continue
        text = path.read_text(encoding="utf-8")
        public = "include" in path.relative_to(source_root).parts
        if public:
            # Remove comments before checking storage declarations. Function declarations
            # are permitted; mutable static/inline objects belong in an implementation unit.
            declarations = re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)
            for storage in re.finditer(r"\b(?:static|inline)\s+([^;{}]+)([;{}])", declarations):
                declaration = storage.group(1)
                head = declaration.split("=", 1)[0]
                function = "(" in head and not re.search(r"\(\s*[*&]", head)
                immutable = re.search(r"\bconstexpr\b", head) or (
                    re.search(r"\bconst\b", head) and "*" not in head and "&" not in head)
                if not function and not immutable:
                    errors.append(f"{path}: mutable static/inline state in public header")
        for dependency in re.findall(r"#include\s*[<\"]somnium/([^/]+)/", text):
            if dependency != module and dependency not in dependencies:
                errors.append(f"{path}: forbidden {module} -> {dependency}")
        if module == "runtime" and public and re.search(r"#include.*somnium/renderer/|\brenderer::", text):
            errors.append(f"{path}: renderer leaked into gameplay contract")
        if public and re.search(r"\bSDL_\w+|#include\s*[<\"](?:SDL3|spdlog)/", text):
            errors.append(f"{path}: third-party type in public interface")
        if re.search(r"#include\s*[<\"]SDL3/SDL\.h", text):
            errors.append(f"{path}: umbrella SDL header crosses native subsystem boundaries")
        if module not in {"gpu", "gpu_imgui"} and re.search(r"#include\s*[<\"]SDL3/SDL_gpu\.h", text):
            errors.append(f"{path}: GPU header outside gpu")
        if module != "audio" and re.search(r"#include\s*[<\"]SDL3/SDL_audio\.h", text):
            errors.append(f"{path}: audio header outside audio")
        if module in {"platform", "gpu", "ui"} and re.search(r"#include.*imgui|#if.*(?:DEBUG_UI|IMGUI)", text, re.I):
            errors.append(f"{path}: optional UI leaked into base implementation")
        if module != "core" and "#include <spdlog/" in text:
            errors.append(f"{path}: logging implementation leaked")
        if module in {"input", "ui"} and re.search(r"#include\s*[<\"]SDL|\bSDL_\w+", text):
            errors.append(f"{path}: SDL leaked into CPU input mapping")
        if module not in {"platform", "platform_imgui"} and re.search(r"\bSDL_Event\b", text):
            errors.append(f"{path}: native event escaped its boundary")
        if re.search(r"\b(?:int|auto)\s+main\s*\(", text) and "tests" not in path.parts:
            errors.append(f"{path}: engine must not define main")
for path in (root / "game").rglob("*"):
    if path.suffix in {".hpp", ".cpp"}:
        text = path.read_text(encoding="utf-8")
        if re.search(r"#include.*somnium/(?:renderer|gpu)/|\b(?:renderer|gpu)::", text):
            errors.append(f"{path}: game depends on rendering implementation")
        if re.search(r"#include\s*[<\"]SDL|\bSDL_\w+|#include.*somnium/audio/", text):
            errors.append(f"{path}: game depends on native/audio output implementation")
# Example code is a public consumer, including its CPU tests. No private headers
# become public merely because the example lives in this checkout.
sys.path.insert(0, str(Path(__file__).resolve().parent / "projects"))
from contract import ContractError, load_project
from check_api import scan
for manifest in (root / "examples").glob("*/project.json"):
    try:
        scan(load_project(manifest), root)
    except (ContractError, OSError) as error:
        errors.append(str(error))
if errors:
    sys.exit("\n".join(errors))
print("Architecture include boundaries: OK")
