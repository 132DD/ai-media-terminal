#!/bin/bash
set -u

export DISPLAY="${DISPLAY:-:0}"
export XAUTHORITY="${XAUTHORITY:-/run/user/$(id -u)/gdm/Xauthority}"

TARGET="${1:-1920x1080}"

case "$TARGET" in
    1600x900)
        MODE_NAME="1600x900_60.00"
        MODELINE="118.25 1600 1696 1856 2112 900 903 908 934 -hsync +vsync"
        ;;
    1920x1080|*)
        MODE_NAME="1920x1080_60.00"
        MODELINE="173.00 1920 2048 2248 2576 1080 1083 1088 1120 -hsync +vsync"
        ;;
esac

if ! xrandr 2>/dev/null | grep -q "$MODE_NAME"; then
    # shellcheck disable=SC2086
    xrandr --newmode "$MODE_NAME" $MODELINE 2>/dev/null || true
    xrandr --addmode Virtual1 "$MODE_NAME" 2>/dev/null || true
fi

xrandr --output Virtual1 --mode "$MODE_NAME"
