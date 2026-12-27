#!/usr/bin/env bash
set -eu
cd -- "$(dirname -- "$0")"
exec 9>.irc.lock
flock -n 9 || { echo "International Rally Championship is already running." >&2; exit 1; }
[[ -d game/FILES && -f game/RAL.EXE ]] || { echo "Missing game data." >&2; exit 1; }
export SDL_RENDER_DRIVER="${SDL_RENDER_DRIVER:-opengl}"
# The window and the 3D raster each hold an OpenGL context. GLVND refuses the second one otherwise.
export __GLVND_DISALLOW_PATCHING=1
exec ./IRC "$@"
