#!/bin/sh
set -eu

IRX_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SERVER_BIN="$IRX_DIR/bin_linux/iRx_Server"

if [ "${1:-}" = "--outputbinarypath" ]; then
    printf '%s\n' "$SERVER_BIN"
    exit 0
fi

if [ ! -x "$SERVER_BIN" ]; then
    echo "iRx Server binary not found: $SERVER_BIN" >&2
    echo "Build or extract the iRx Linux Server package into bin_linux/." >&2
    exit 1
fi

cd "$IRX_DIR"
exec "$IRX_DIR/bin_linux/run_server.sh" "$@"
