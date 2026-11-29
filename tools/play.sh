#!/bin/sh
# Builds the game if needed and runs it. usage: tools/play.sh IMAGE LEVEL [options], see socom_play.
set -eu
exec env SOCOM_PROGRAM=socom_play "$(dirname "$0")/view.sh" "$@"
