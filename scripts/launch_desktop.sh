#!/bin/bash
set -u

APP_DIR="$(cd "$(dirname "$0")" && pwd)"
export DISPLAY="${DISPLAY:-:0}"
export XDG_RUNTIME_DIR="/run/user/$(id -u)"

if [ ! -e /dev/ubuntu_lcd ] || [ ! -e /dev/ubuntu_event ]; then
    echo "[启动器] 检测到虚拟屏驱动未加载，正在运行 \$HOME/lcd/load_drv.sh ..."
    if [ -x "$HOME/lcd/load_drv.sh" ]; then
        sudo "$HOME/lcd/load_drv.sh"
    fi
fi

if ! pgrep -x VTSLcd >/dev/null 2>&1; then
    if [ -x "$HOME/lcd/VTSLcd" ]; then
        echo "[启动器] 正在启动虚拟 LCD 显示器 VTSLcd ..."
        nohup "$HOME/lcd/VTSLcd" >/tmp/vtslcd.log 2>&1 &
        sleep 0.6
    fi
fi

if [ -f "$HOME/.ai_env" ]; then
    # shellcheck disable=SC1090
    source "$HOME/.ai_env"
fi

cd "$APP_DIR" || {
    echo "[启动器] 无法进入目录: $APP_DIR"
    read -r -p "按回车键退出..." _
    exit 1
}

./ai_media_terminal
rc=$?
if [ "$rc" -ne 0 ]; then
    echo ""
    echo "[启动器] 程序异常退出 (exit=$rc)。按回车键关闭终端窗口..."
    read -r _
fi
exit "$rc"
