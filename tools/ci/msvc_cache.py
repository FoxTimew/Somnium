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


def preserves_output(arguments, build, cwd, environment):
    # sccache 0.18 strips non-UTF-8 bytes from redirected MSVC diagnostics
    # (upstream #2864), including accented /showIncludes paths. Native MSVC
    # preserves these bytes; Ninja understands its local-codepage output.
    values = [str(build), str(cwd), *arguments]
    values.extend(environment.get(name, '') for name in ('INCLUDE', 'EXTERNAL_INCLUDE'))
    return all(value.isascii() for value in values)


def main():
    if len(sys.argv) < 3:
        raise SystemExit("usage: msvc_cache.py <build-root> <compiler> [arguments...]")
    build, command = Path(sys.argv[1]).resolve(), sys.argv[2:]
    environment = dict(os.environ)
    if not preserves_output(command, build, Path.cwd(), environment):
        print('Somnium: bypassing sccache for non-ASCII MSVC paths (upstream #2864)',
              file=sys.stderr, flush=True)
        raise SystemExit(subprocess.run(command, env=environment).returncode)
    if generated_includes(command[1:], build):
        identity = environment.get("SCCACHE_C_CUSTOM_CACHE_BUSTER", "") + "\n" + str(build)
        environment["SCCACHE_C_CUSTOM_CACHE_BUSTER"] = hashlib.sha256(identity.encode()).hexdigest()
    raise SystemExit(subprocess.run(["sccache", *command], env=environment).returncode)


if __name__ == "__main__":
    main()
