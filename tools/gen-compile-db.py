#!/usr/bin/env python3
"""Turn arduino-cli's build/compile_commands.json into one clangd can use.

arduino-cli indexes its preprocessed build/sketch/ copies, not the real
sources, so clangd never matches an entry and falls back to a guess. This
rewrites the entries onto the real files, expands @response files, drops
Xtensa-only flags host clang rejects, and adds the include paths / defines
that make host clang parse ESP32 headers correctly (32-bit pointers via
-m32, __XTENSA__ so IDF headers take the Xtensa branches, -nostdinc so the
host glibc doesn't collide with the toolchain's libc/libstdc++).

Regenerate after every build: make compile-db
"""

import glob
import json
import os
import re
import shlex
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DB = os.path.join(ROOT, "build", "compile_commands.json")
OUT_DB = os.path.join(ROOT, "compile_commands.json")
SKETCH_DIR = os.path.join(ROOT, "matrix-onion-tracker")
BUILD_SKETCH = os.path.join(ROOT, "build", "sketch")

# Xtensa-GCC-only arguments host clang rejects outright.
DROP = {
    "-mlongcalls",
    "-mdisable-hardware-atomics",
    "-mfix-esp32-psram-cache-issue",
    "-mfix-esp32-psram-cache-strategy=memw",
    "-fstrict-volatile-bitfields",
    "-fno-tree-switch-conversion",
}


def real_path(entry_file):
    """Map a build/sketch copy back to its real source file."""
    if not entry_file.startswith(BUILD_SKETCH + os.sep):
        return entry_file
    rel = os.path.relpath(entry_file, BUILD_SKETCH)
    if rel.endswith(".ino.cpp"):
        rel = rel[: -len(".cpp")]  # .ino.cpp -> .ino
    return os.path.join(SKETCH_DIR, rel)


def host_clang():
    """Absolute path of the unwrapped clang binary, bypassing any Nix wrapper.

    clangd probes the compiler binary to discover default system includes;
    the Nix clang wrapper injects -isystem paths for glibc/gcc headers even
    for commands that carry -nostdinc, and under -m32 those break parsing
    (gnu/stubs-32.h). The wrapper script embeds the unwrapped binary's path,
    so pull it out and use that instead.
    """
    p = shutil.which("clang")
    if not p:
        return "clang"
    try:
        with open(os.path.realpath(p), errors="ignore") as f:
            text = f.read()
        m = re.search(r"(/nix/store/[a-z0-9]+-clang-[0-9][^/\s]*/bin/clang)", text)
        if m and os.path.exists(m.group(1)):
            return m.group(1)
    except OSError:
        pass
    return p


def toolchain_dirs():
    """-isystem dirs host clang needs in place of its own system includes."""
    # Shim first: neutralizes glibc include paths the Nix clangd wrapper
    # injects even under -nostdinc (features.h fails on the absent
    # gnu/stubs-32.h under -m32; see tools/lsp-shim).
    dirs = [os.path.join(ROOT, "tools", "lsp-shim")]
    try:
        rd = subprocess.run([host_clang(), "-print-resource-dir"], capture_output=True,
                            text=True, check=True).stdout.strip()
        dirs.append(os.path.join(rd, "include"))
    except (OSError, subprocess.CalledProcessError):
        print("warning: clang not found; skipping resource-dir includes", file=sys.stderr)
    for tc in glob.glob(os.path.join(ROOT, ".arduino/data/packages/esp32/tools/esp-x32/*/xtensa-esp-elf")):
        dirs += [os.path.join(tc, "include"), os.path.join(tc, "sys-include")]
    for cxx in glob.glob(os.path.join(ROOT, ".arduino/data/packages/esp32/tools/esp-x32/*/picolibc/xtensa-esp-elf/include/c++/*")):
        dirs += [cxx, os.path.join(cxx, "xtensa-esp-elf")]
    return dirs


def main():
    with open(SRC_DB) as f:
        db = json.load(f)
    extra = toolchain_dirs()

    out, seen = [], set()
    for entry in db:
        file = real_path(entry["file"])
        if not os.path.exists(file) or file in seen:
            continue
        seen.add(file)
        args = []
        for a in entry["arguments"]:
            if a.startswith("@"):
                with open(a[1:]) as rf:
                    args += shlex.split(rf.read())
            else:
                args.append(a)
        args[0] = host_clang()  # host clang; the xtensa driver only matters for linking
        args = [a for a in args if a not in DROP]
        args += ["-nostdinc", "-D__XTENSA__", "-m32"]
        for d in extra:
            args += ["-isystem", d]
        out.append({"directory": ROOT, "file": file, "arguments": args,
                    "output": entry.get("output", "")})

    with open(OUT_DB, "w") as f:
        json.dump(out, f, indent=1)
    print(f"wrote {OUT_DB} ({len(out)} entries)")


if __name__ == "__main__":
    main()
