#!/usr/bin/env python3
"""Keep cached MSVC /showIncludes records within their generated-header build.
Ordinary source headers retain cross-run reuse; generated include paths do not.
"""
import hashlib
import os
from pathlib import Path
import subprocess
import sys


def generated_includes(arguments, build):
    build = Path(build).resolve()
    expect_path = False
    for argument in arguments:
        path = None
        if expect_path:
            path, expect_path = argument, False
        elif argument.startswith("@"):
            # A response file may contain generated include directories. Isolate
            # conservatively rather than interpreting a second quoting grammar.
            return True
        else:
            for prefix in ("/external:I", "-external:I", "/I", "-I"):
                if argument.startswith(prefix):
                    path = argument[len(prefix):]
                    if not path:
                        expect_path = True
                    break
        if path and Path(path).resolve().is_relative_to(build):
            return True
    return False


def main():
    if len(sys.argv) < 3:
        raise SystemExit("usage: msvc_cache.py <build-root> <compiler> [arguments...]")
    build, command = Path(sys.argv[1]).resolve(), sys.argv[2:]
    environment = dict(os.environ)
    if generated_includes(command[1:], build):
        identity = environment.get("SCCACHE_C_CUSTOM_CACHE_BUSTER", "") + "\n" + str(build)
        environment["SCCACHE_C_CUSTOM_CACHE_BUSTER"] = hashlib.sha256(identity.encode()).hexdigest()
    raise SystemExit(subprocess.run(["sccache", *command], env=environment).returncode)


if __name__ == "__main__":
    main()
