#!/bin/sh
# Shows what failed in a log on the page of a GitHub run, as its logs are only for who signs in. usage: tools/annotate.sh LOG
set -eu
[ -f "$1" ] || exit 0
# One annotation of at most some lines, as a step shows ten and each has a size.
found=$(grep -E 'error:|undefined reference|FAILED:|\*\*\*|\((Failed|Exit code|SEGFAULT|Timeout|Not Run|Subprocess)|what\(\):|needs lib|Error' "$1" | grep -v -e '^FAILED: \[code' -e '^ *from ' | sort -u | cut -c1-240 | head -40 |
	awk '{ gsub(/%/, "%25"); gsub(/\r/, ""); printf "%s%%0A", $0 }')
[ -z "$found" ] || echo "::error::$found"
