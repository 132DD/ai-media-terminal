# 基于 Linux 虚拟屏的 AI 个性化多媒体终端

一个面向嵌入式 Linux 虚拟屏（`800×480 RGB32 Framebuffer` + `/dev/ubuntu_event` 触控事件）与桌面 Linux 环境的多媒体智能终端工程。全界面采用纯 C99 软件渲染与自研 UTF-8 中文点阵字体引擎，零外部 GUI 库依赖。

---

## 核心特性

- **12 页高分辨率玻璃拟态触控界面 (`800×480`)**：首页驾驶舱、智能相册、Hi-Fi 音乐中心、内嵌式视频播放、AI 口味画像、自然语言生成歌单、私人反馈电台、双人共同歌单、音乐相册主题联动、听歌报告（支持 800×480 BMP 导出）、团队与系统设置，支持深色/浅色一键切换。
- **10Hz 真实 PCM 8 频段能量谱 & 平滑阻尼动画**：基于 Hann 窗与 Goertzel DFT 对 WAV / MPlayer 解码后的真实 PCM 音频进行 10Hz 采样与 `WFV2` 二进制缓存，异步后台解码、帧间线性插值 + Attack/Release 包络与峰值回落，音乐控制台支持任意位置点按/拖动进度条与音量滑块。
- **内嵌帧缓冲视频播放**：通过 `mplayer -vo yuv4mpeg` 管道解码并 BT.601 转码至 `560×316 RGB32`，直接绘入虚拟屏舞台区域，无需弹出额外播放器窗口。
- **多用户严格隔离与真实统计系统**：A/B 双用户独立配置与收藏；自动剔除测试模式试听与拖进度跳尾完播；支持同步 `.lrc` 歌词、断点续播与定时停止。
- **可配置 OpenAI-Compatible AI 桥接**：通过 `scripts/ai_bridge.py` 异步调用外部大模型（支持 DeepSeek 等 OpenAI 兼容接口）生成口味解析、自然语言选曲、DJ 导语与双人歌单，未配置密钥或断网时平滑降级至本地规则引擎。

---

## 目录结构

```text
ai_media_terminal/
├── src/                      # 纯 C99 核心源码（图形原语/字库/触控/播放器/推荐引擎/12页UI）
├── tests/                    # 自动化边界与集成测试套件
├── scripts/
│   ├── ai_bridge.py          # 异步 AI HTTP/JSON 适配桥接脚本
│   ├── gen_media_assets.py   # 一键生成示例 WAV/LRC、AVI 视频与 BMP 相册素材
│   ├── gen_font_pack.py      # 扫描字符集生成 zh_font16.bin / zh_font24.bin 点阵字库
│   ├── launch_desktop.sh     # 桌面启动脚本
│   └── set_vm_resolution.sh  # 虚拟机 xrandr 宽屏分辨率设置脚本
├── config/
│   └── ai_config.example.json # AI 模型服务配置模板（不含任何密钥）
├── assets/
│   └── app_icon.png          # 应用图标
├── Makefile
├── check_env.sh
└── start_terminal.sh
```

---

## 快速构建与运行

### 1. 安装依赖（Ubuntu / Debian）

```bash
sudo apt update
sudo apt install -y build-essential mplayer python3 python3-pil fonts-noto-cjk
```

### 2. 生成示例素材与中文字库（首次运行）

仓库不包含音视频与二进制字库文件，请先生成示例演示素材与点阵字库：

```bash
python3 scripts/gen_media_assets.py
python3 scripts/gen_font_pack.py
```

*(也可在 `media/music/` 下放入你自己的 `.mp3`/`.wav` 文件并配置 `catalog.json`。)*

### 3. 编译并运行自动化测试

```bash
make clean && make
./ai_media_terminal --prewarm-waveforms
./test_suite
```

### 4. 启动终端

```bash
./start_terminal.sh
# 或在无 /dev/ubuntu_lcd 虚拟屏硬件的环境下离屏渲染 12 页预览：
./ai_media_terminal --self-render-pages
```

---

## 配置 AI 模型接口（可选）

1. 复制示例配置文件：
   ```bash
   cp config/ai_config.example.json config/ai_config.json
   ```
2. 编辑 `config/ai_config.json`，将 `"enabled"` 改为 `true`，按需调整 `base_url` 与 `model`（默认预置 `https://api.deepseek.com` 与 `deepseek-flash`）。
3. **不要将密钥写入源码或配置文件**，请通过环境变量注入：
   ```bash
   export DEEPSEEK_API_KEY="your-api-key"
   # 或写入 ~/.ai_env（chmod 600 ~/.ai_env），start_terminal.sh 会自动加载
   ```
