"""PlatformIO pre-build script that injects HEHKUBUS_FW_VERSION from VERSION.

If HEHKUBUS_FW_VERSION is already set (for example via PLATFORMIO_BUILD_FLAGS
in GitHub Actions CI), this script leaves it untouched.
"""

Import("env")  # type: ignore[name-defined]

import os
import subprocess
from pathlib import Path


def _already_defined() -> bool:
    env_flags = os.environ.get("PLATFORMIO_BUILD_FLAGS", "")
    if "HEHKUBUS_FW_VERSION" in env_flags:
        return True
    for item in env.get("CPPDEFINES", []):  # type: ignore[name-defined]
        if item == "HEHKUBUS_FW_VERSION":
            return True
        if isinstance(item, (list, tuple)) and item and item[0] == "HEHKUBUS_FW_VERSION":
            return True
    return False


if not _already_defined():
    project_dir = Path(env.subst("$PROJECT_DIR"))  # type: ignore[name-defined]
    version_file = project_dir / "VERSION"
    base_ver = version_file.read_text(encoding="utf-8").strip() if version_file.is_file() else "0.5.0"

    short_sha = ""
    try:
        short_sha = subprocess.check_output(
            ["git", "rev-parse", "--short=7", "HEAD"],
            cwd=str(project_dir),
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
    except Exception:
        short_sha = ""

    fw_ver = f"{base_ver}-local.{short_sha}" if short_sha else f"{base_ver}-local"
    env.Append(  # type: ignore[name-defined]
        CPPDEFINES=[("HEHKUBUS_FW_VERSION", env.StringifyMacro(fw_ver))]  # type: ignore[name-defined]
    )
