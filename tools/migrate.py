#!/usr/bin/env python3
"""Build the Arduino library (src/) from the original xiph/flac sources.

The original sources live in the git submodule `original/flac`.  This script
copies the parts of libFLAC which are needed by the Arduino library into
`src/` using the flat layout the library expects, and patches them:

  original/flac/include/FLAC/*.h               -> src/FLAC/
  original/flac/include/share/**/*.h           -> src/share/
  original/flac/src/libFLAC/*.c                -> src/libFLAC/
  original/flac/src/libFLAC/deduplication/*.c  -> src/libFLAC/deduplication/*.inc
  original/flac/src/libFLAC/include/private/   -> src/private/
  original/flac/src/libFLAC/include/protected/ -> src/protected/
  original/flac/COPYING.*                      -> COPYING.*

Patches:
  * `#include <config.h>` is replaced with `#include <flac_config.h>` and the
    guarding `#ifdef HAVE_CONFIG_H` also accepts `ARDUINO`.
  * `#include "deduplication/x.c"` becomes `x.inc` (see COPY_RULES).
  * src/flac_config.h is generated from tools/flac_config.h.in.
  * the version is written to library.properties.

Files which are maintained by hand (src/flac.h) are never touched.

Usage:  python3 tools/migrate.py [--original DIR] [--dest DIR] [--dry-run]
"""
import argparse
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# (source dir relative to original, glob, destination dir relative to dest, recursive)
COPY_RULES = [
    ("include/FLAC", "*.h", "src/FLAC", False),
    ("include/share", "*.h", "src/share", True),
    ("src/libFLAC", "*.c", "src/libFLAC", False),
    # function bodies which are #included by other files: they must not have a
    # .c extension, otherwise Arduino / the CMake glob would compile them alone
    ("src/libFLAC/deduplication", "*.c", "src/libFLAC/deduplication", False),
    ("src/libFLAC/include/private", "*.h", "src/private", False),
    ("src/libFLAC/include/protected", "*.h", "src/protected", False),
]
# directories below dest which are completely owned by this script
GENERATED_DIRS = ["src/FLAC", "src/share", "src/libFLAC", "src/private", "src/protected"]
LICENSE_FILES = ["COPYING.FDL", "COPYING.GPL", "COPYING.LGPL", "COPYING.Xiph"]

GUARD_RE = re.compile(r"^#ifdef HAVE_CONFIG_H[ \t]*\r?\n(#\s*include <)config\.h>", re.M)
BARE_RE = re.compile(r"^#include <config\.h>", re.M)


def detect_version(original: Path) -> str:
    text = (original / "CMakeLists.txt").read_text()
    m = re.search(r"project\s*\(\s*FLAC\s+VERSION\s+([0-9][0-9.]*)", text)
    if not m:
        m = re.search(r"AC_INIT\(\[flac\],\[([0-9][0-9.]*)\]", (original / "configure.ac").read_text())
    if not m:
        sys.exit("could not determine the FLAC version")
    return m.group(1)


DEDUP_RE = re.compile(r'^(#\s*include "deduplication/[A-Za-z0-9_]+)\.c"', re.M)


def patch_source(text: str) -> str:
    text = DEDUP_RE.sub(r'\1.inc"', text)
    text = GUARD_RE.sub(r"#if defined(HAVE_CONFIG_H) || defined(ARDUINO)\n\1flac_config.h>", text)
    text = BARE_RE.sub("#include <flac_config.h>", text)
    return text


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--original", type=Path, default=ROOT / "original" / "flac")
    ap.add_argument("--dest", type=Path, default=ROOT)
    ap.add_argument("--dry-run", action="store_true", help="only report what would be done")
    args = ap.parse_args()
    original, dest = args.original.resolve(), args.dest.resolve()

    if not (original / "include" / "FLAC").is_dir():
        sys.exit(f"{original} is empty - run: git submodule update --init")
    version = detect_version(original)
    print(f"original: {original}\nversion : {version}\ndest    : {dest}")

    # collect files first so that a failure does not leave a half migrated tree
    plan = []
    for src_dir, pattern, dst_dir, recursive in COPY_RULES:
        base = original / src_dir
        files = base.rglob(pattern) if recursive else base.glob(pattern)
        for f in sorted(files):
            target = dest / dst_dir / f.relative_to(base)
            if dst_dir.endswith("deduplication"):
                target = target.with_suffix(".inc")
            plan.append((f, target))
    if not plan:
        sys.exit("nothing to copy")

    unpatched = 0
    if not args.dry_run:
        for d in GENERATED_DIRS:
            shutil.rmtree(dest / d, ignore_errors=True)
    for f, target in plan:
        data = f.read_bytes().decode("utf-8", errors="surrogateescape")
        patched = patch_source(data)
        if "config.h>" in patched and "flac_config.h>" not in patched and f.suffix in (".c", ".h"):
            unpatched += 1
            print(f"warning: config.h left in {f}")
        if not args.dry_run:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(patched.encode("utf-8", errors="surrogateescape"))
    print(f"{'would copy' if args.dry_run else 'copied'} {len(plan)} files")

    if not args.dry_run:
        for name in LICENSE_FILES:
            if (original / name).exists():
                shutil.copy2(original / name, dest / name)
        template = (ROOT / "tools" / "flac_config.h.in").read_text()
        (dest / "src" / "flac_config.h").write_text(template.replace("@VERSION@", version))
        props = dest / "library.properties"
        text = props.read_text()
        props.write_text(re.sub(r"^version=.*$", f"version={version}", text, flags=re.M))
        print(f"wrote src/flac_config.h and library.properties (version {version})")
    return 1 if unpatched else 0


if __name__ == "__main__":
    sys.exit(main())
