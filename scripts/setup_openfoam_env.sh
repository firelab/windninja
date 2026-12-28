#!/bin/bash
set -euo pipefail
[[ $1 == ON ]] || exit 0

# Move only the exact installer-generated block. Preserve user edits and symlinks.
python3 - "$HOME/.bashrc" <<'PY'
import os
import re
from pathlib import Path
import sys
import tempfile

rc = Path(sys.argv[1]).resolve()
block = b"""# WindNinja OpenFOAM 11 initialization
if [[ ${WM_PROJECT_DIR:-} != /opt/openfoam11 || ${WM_PROJECT_VERSION:-} != 11 ]] && [[ -r /opt/openfoam11/etc/bashrc ]]; then
    source /opt/openfoam11/etc/bashrc
fi
"""
original = rc.read_bytes() if rc.exists() else b""
content = re.sub(b"^" + re.escape(block), b"", original, flags=re.MULTILINE)
if content and not content.endswith(b"\n"):
    content += b"\n"
updated = content + block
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
    print(f"Configured OpenFOAM 11 as the default in {rc} for future Bash sessions.")
PY
