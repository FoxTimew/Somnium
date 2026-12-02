"""Public helpers for project-owned proof scripts, invoked through proof_script.py.
Frame conversion and validation keep the same implementation as engine GPU proofs.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.presentation.capture import convert_frame, check_ui
from tools.gpu.compare import read_png, write_png
from tools.gpu.run import native_validation_error
from tools.gameplay.publish import replace

__all__ = ["convert_frame", "check_ui", "read_png", "write_png",
           "native_validation_error", "replace"]
