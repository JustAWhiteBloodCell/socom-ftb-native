#!/bin/sh
# Builds the menus if needed and runs them. usage: tools/menu.sh IMAGE [MOVIE] [options], see socom_menu.
set -eu
exec env SOCOM_PROGRAM=socom_menu "$(dirname "$0")/view.sh" "$@"
