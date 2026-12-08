# Script de PlatformIO (extra_scripts = pre:...).
# Genera fw_version.h con la version del firmware y la fecha de compilacion:
#   FW_VERSION    -> `git describe --tags --always` (p. ej. "v2.0-3-g08f564f"),
#                    con "-dirty" si hay cambios sin commitear en este proyecto.
#   FW_BUILD_DATE -> "dd/mm/aa hh:mm", hora de Madrid.
# fw_version.h no se versiona (.gitignore); si no existe, basic_defines.h
# usa valores por defecto.

Import("env")  # noqa: F821 (lo inyecta PlatformIO)

import datetime
import os
import subprocess

project_dir = env.subst("$PROJECT_DIR")  # noqa: F821


def git(*args):
    # --no-optional-locks: no reescribir el indice de git al consultar.
    # safe.directory: el repo puede pertenecer a otro usuario (Docker).
    cmd = [
        "git", "--no-optional-locks",
        "-c", "safe.directory=*",
        "-c", "core.autocrlf=true",
        "-c", "core.fileMode=false",
        *args,
    ]
    try:
        return subprocess.check_output(
            cmd, cwd=project_dir, stderr=subprocess.DEVNULL, text=True
        ).strip()
    except Exception:
        return None


version = git("describe", "--tags", "--always", "--abbrev=7") or "desconocida"
status = git("status", "--porcelain", "--", ".")
if status:
    version += "-dirty"

try:
    from zoneinfo import ZoneInfo

    now = datetime.datetime.now(ZoneInfo("Europe/Madrid"))
except Exception:
    now = datetime.datetime.now()
build_date = now.strftime("%d/%m/%y %H:%M")

content = (
    "// Generado por scripts/fw_version.py. No editar.\n"
    "#pragma once\n"
    '#define FW_VERSION "{}"\n'
    '#define FW_BUILD_DATE "{}"\n'
).format(version, build_date)

path = os.path.join(project_dir, "fw_version.h")
try:
    with open(path, "r", encoding="utf-8") as f:
        old = f.read()
except OSError:
    old = None
if old != content:
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)

print("Firmware: {} ({})".format(version, build_date))
