#!/bin/sh
set -eu
IRX_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
CLIENT_BIN="$IRX_DIR/bin_unix/iRx_Client"
if [ "${1:-}" = "--outputbinarypath" ]; then
    printf "%s\n" "$CLIENT_BIN"
    exit 0
fi
if [ ! -x "$CLIENT_BIN" ]; then
    echo "iRx Client binary not found: $CLIENT_BIN" >&2
    echo "The supported packaged client is Windows 32-bit (bin_win32/iRx_Client.exe)." >&2
    exit 1
fi
cd "$IRX_DIR"
exec "$CLIENT_BIN" --home="$HOME/.irx" --init "$@"
