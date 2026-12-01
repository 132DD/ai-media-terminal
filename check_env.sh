#!/bin/bash
set -u
APP_DIR="$(cd "$(dirname "$0")" && pwd)"
echo "=== AI 多媒体终端运行环境检查 ==="
for cmd in gcc make mplayer python3; do
    if command -v "$cmd" >/dev/null 2>&1; then
        echo "  [OK] $cmd -> $(command -v "$cmd")"
    else
        echo "  [MISSING] $cmd"
    fi
done
python3 -c "import PIL; print('  [OK] Pillow:', PIL.__version__)" 2>/dev/null || echo "  [WARN] Pillow 未安装 (仅生成演示图与字体点阵时需要)"
for dev in /dev/ubuntu_lcd /dev/ubuntu_event; do
    if [ -e "$dev" ]; then
        echo "  [OK] $dev"
    else
        echo "  [NOT LOADED] $dev"
    fi
done
[ -f "$APP_DIR/config/ai_config.json" ] && echo "  [INFO] config/ai_config.json 已配置" || echo "  [INFO] 未创建 config/ai_config.json（默认本地规则降级，可复制 config/ai_config.example.json）"
