#!/usr/bin/env sh
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
STATE_DIR="${FREDVICE_STATE_DIR:-$HERE/vice-state}"
MONITOR="${FREDVICE_MONITOR:-127.0.0.1:6510}"
VICE="${VICE:-/usr/bin/x64sc}"

mkdir -p "$STATE_DIR/cache" "$STATE_DIR/config" "$STATE_DIR/state"

XDG_CACHE_HOME="$STATE_DIR/cache" \
XDG_CONFIG_HOME="$STATE_DIR/config" \
XDG_STATE_HOME="$STATE_DIR/state" \
exec "$VICE" -remotemonitor -remotemonitoraddress "$MONITOR" "$@"
