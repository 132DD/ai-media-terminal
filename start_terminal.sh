#!/bin/bash
set -e
APP_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$APP_DIR"

if [ -f "$HOME/.ai_env" ]; then
    # shellcheck disable=SC1090
    . "$HOME/.ai_env"
fi

if [ ! -e /dev/ubuntu_lcd ] || [ ! -e /dev/ubuntu_event ]; then
    echo "检测到虚拟屏设备节点未加载，正在尝试运行 \$HOME/lcd/load_drv.sh (可能需要 sudo 密码)..."
    if [ -x "$HOME/lcd/load_drv.sh" ]; then
        "$HOME/lcd/load_drv.sh"
    fi
fi

if ! pgrep -x VTSLcd >/dev/null 2>&1 && [ -x "$HOME/lcd/VTSLcd" ]; then
    "$HOME/lcd/VTSLcd" >/dev/null 2>&1 &
    sleep 0.5
fi

if [ ! -x "$APP_DIR/ai_media_terminal" ]; then
    make
fi

exec "$APP_DIR/ai_media_terminal" "$@"
