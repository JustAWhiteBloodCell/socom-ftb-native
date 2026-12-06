#!/bin/sh
# Run by the scripts that build in the Flatpak SDK. Prints the flatpak flags that share one compiler cache among all
# worktrees, which the sandbox would otherwise keep from the host. usage: flatpak run $(tools/build_env.sh) ...
dir=${XDG_CACHE_HOME:-$HOME/.cache}/socom-ccache
mkdir -p "$dir"
echo "--filesystem=$dir --env=CCACHE_DIR=$dir"
