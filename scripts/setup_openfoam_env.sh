#!/bin/bash
set -euo pipefail
[[ $1 == ON ]] || exit 0

# Move only the exact installer-generated block. Preserve user edits and symlinks.
python3 - "$HOME/.bashrc" "${2:-11}" <<'PY'
import os
import re
from pathlib import Path
import sys
import tempfile

rc = Path(sys.argv[1]).resolve()
version = sys.argv[2]
if version not in ("11", "14"):
    sys.exit("Expected OpenFOAM 11 or 14")
template = b"""# WindNinja OpenFOAM @VERSION@ initialization
if [[ ${WM_PROJECT_DIR:-} != /opt/openfoam@VERSION@ || ${WM_PROJECT_VERSION:-} != @VERSION@ ]] && [[ -r /opt/openfoam@VERSION@/etc/bashrc ]]; then
    source /opt/openfoam@VERSION@/etc/bashrc
fi
"""
original = rc.read_bytes() if rc.exists() else b""


def setup_block(number):
    return template.replace(b"@VERSION@", number.encode())


content = original
for number in ("11", "14"):
    content = re.sub(b"^" + re.escape(setup_block(number)), b"", content, flags=re.MULTILINE)
if content and not content.endswith(b"\n"):
    content += b"\n"
updated = content + setup_block(version)
if updated != original:
    with tempfile.NamedTemporaryFile(dir=rc.parent, delete=False) as stream:
        temp = Path(stream.name)
        try:
            stream.write(updated)
            stream.flush()
            if rc.exists():
                temp.chmod(rc.stat().st_mode)
            os.replace(temp, rc)
        finally:
            temp.unlink(missing_ok=True)
    print(f"Configured OpenFOAM {version} as the default in {rc} for future Bash sessions.")
PY
