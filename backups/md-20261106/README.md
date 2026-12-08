# ARM 资料包（系统配置 + Waydroid 3D）

本目录记录 Radxa Orion O6 上的两类工作：**整机系统配置**，以及 **Waydroid（Android 13 + Mali-G720）的 3D/AnTuTu 排查**。

## 先看

- **[AGENT-HANDOVER.md](AGENT-HANDOVER.md) —— 给下一位 Agent 的入口**
  - 30 秒状态、阅读顺序、**红线（7 条不能做的事）**、验证命令、故障恢复、未完成事项
  - 如果你是接手的 AI Agent，从这份开始
- [OrionO6-系统配置-操作全记录.md](OrionO6-系统配置-操作全记录.md)
  - 换国内源、中文输入法、KDE Plasma、Firefox 默认、桌面启动器
  - NVIDIA TITAN V 驱动（计算专用，显示留核显）、CUDA 12.6 + 自编译 PyTorch sm_70
  - GPT-SoVITS 语音合成环境、GPU 推理实测（比 CPU 快 17~20 倍）
  - 禁止熄屏/休眠、音频播放器、踩过的 10 个坑与回滚方式
- [NPU/NPU.MD](NPU/NPU.MD)
  - NPU（`/dev/aipu`）折腾记录：硬件正常、1.2 GHz 满频，但公开软件栈驱动不了
  - 实测算力 5~20 GFLOPS（标称 45/60 TOPS），GPT-SoVITS v5dev 跑不动 → 仍用 GPU/CPU
- [OrionO6-Waydroid-3D-操作全记录.md](OrionO6-Waydroid-3D-操作全记录.md)
  - 全部操作、命令、日志证据、当前状态、已知限制
  - 结论：2D/零拷贝窗口正常；AnTuTu 1,395,336 / GPU 0；AnTuTu 3D 黑屏，卡在 Unreal 需要的 `VK_EXT_shader_viewport_index_layer`，Mali 驱动未暴露。

## 目录

| 路径 | 内容 |
|---|---|
| `AGENT-HANDOVER.md` | **给下一位 Agent 的入口**：状态、红线、验证、恢复 |
| `OrionO6-系统配置-操作全记录.md` | 整机系统配置全部操作（源、输入法、桌面、显卡、CUDA、TTS、电源、音频） |
| `state/system-info.txt` | 2026-11-05 系统状态快照（内核/GPU/torch/服务/磁盘） |
| `NVIDIA驱动安装说明.md` | 驱动重装独立说明（5 个关键开关 + 回滚） |
| `NPU/` | NPU（`/dev/aipu`）可行性验证：`NPU.MD` 记录 + 6 个探测/基准脚本 |
| `scripts/` | 可执行脚本：lmkd、外置存储、Vulkan ICD、AnTuTu、HWC/gralloc 补丁、状态/备份 |
| `captures/AnTuTu-得分-1395336.png` | AnTuTu 结果截图 |
| `out-waydroid-hwc-arm-stride.tar.gz` | 最终 HWC 包（489,992 B，SHA256 27356baa…） |
| `out-waydroid-mali.tar.gz` | Mali 用户态/gralloc 包 |
| `历史-Waydroid-交接文档-v10.md` | 之前的窗口/零拷贝交接文档 |
| `backups/` | 运行 `09-backup-restore-waydroid.sh backup` 后的备份 |

## 快速检查

```bash
sudo /home/radxa/Desktop/ARM/scripts/10-check-status.sh
```

## 快速启动

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
sudo systemctl start waydroid-container
waydroid session start &
waydroid show-full-ui
```

## 交接须知

本目录可直接打包外发（`tar czf ARM-交接包-<日期>.tar.gz ARM`），注意事项：

- 包内**不含任何口令、密钥、token**；sudo 密码请通过安全渠道另行告知
- `scripts/` 下脚本按 `sudo` 运行设计，路径写死为 `/home/radxa/...`，换机器/换用户需改
- 系统配置文档里的路径、设备名（`0000:c1:00.0`、`card1-DP-2`）都针对这一台 Orion O6
- 完整性校验：`sha256sum -c MANIFEST.sha256`

## 重要提醒

- 不要 `waydroid init -f`。
- 当前并非“3D 已修好”：GPU 分为 0，AnTuTu 3D 仍然黑屏。
- A14 源码构建未完成，构建机已关闭。
