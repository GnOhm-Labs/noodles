#!/bin/bash
# electractrl-<version>.zip: the Electra One mod, its test script and the preset, for a norns
# without Noodles. A download of its own on each release, beside the installer
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
version="$(sed -n 's/^#define NOODLES_VERSION "\(.*\)"/\1/p' "$repo/matron/src/platform/macos/device_skin.h")"
out="${1:-$(dirname "$repo")/electractrl-$version.zip}"
python -I - "$(cygpath -w "$repo")" "$(cygpath -w "$out")" <<'PY'
import os, sys, zipfile
repo, out = sys.argv[1:]
electra = os.path.join(repo, "windows", "electra")
files = {"README.md": "PACK.md", "noodles.epr": "noodles.epr", "noodles.lua": "noodles.lua",
         "electractrl/lib/mod.lua": "electractrl/lib/mod.lua",
         "electractrl/lib/seq.lua": "electractrl/lib/seq.lua",
         "electratest/electratest.lua": "electratest/electratest.lua"}
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for name, source in files.items():
        z.write(os.path.join(electra, source), name)
    z.write(os.path.join(repo, "LICENSE.txt"), "LICENSE.txt")
print(out)
PY
