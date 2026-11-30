"""Reject invalid application gains before creating a window or audio device.
Valid mute/gain options are exercised by the ordinary sandbox window smoke test.
"""
import subprocess
import sys

executable = sys.argv[1]
for arguments in [["--gain"], ["--mute", "--gain"], *[
    ["--gain", value] for value in ["nan", "inf", "-0.1", "4.1", "0.5junk", "", "1e999"]]]:
    result = subprocess.run([executable, *arguments], capture_output=True, text=True, timeout=10)
    assert result.returncode == 2, (arguments, result.returncode, result.stdout, result.stderr)
print("Invalid audio gains rejected before device creation")
