# NVIDIA TITAN V 驱动安装说明（只做计算，显示留在核显）

> 适用机器：Radxa Orion O6（CIX P1 + Immortalis-G720 核显）· Debian 12 bookworm aarch64
> 独显：NVIDIA GV100 [TITAN V]，PCIe 3.0 x8，12 GB
> 驱动：`NVIDIA-Linux-aarch64-580.196.07.run`
> 最后更新：2026-11-02

---

## 0. 一句话版本

```bash
sudo sh NVIDIA-Linux-aarch64-580.196.07.run \
  --silent --dkms \
  --no-drm --no-opengl-files --no-x-check \
  --no-distro-scripts --no-rebuild-initramfs --skip-module-load
```

**`--no-drm` 和 `--no-opengl-files` 这两个绝对不能省**，省了就可能开机黑屏（原因见第 5 节）。

---

## 1. 装之前先确认

```bash
# 1) 卡在不在
lspci -nn | grep -i nvidia
# 期望：c1:00.0 VGA compatible controller: NVIDIA Corporation GV100 [TITAN V] [10de:1d81]

# 2) 内核头文件在不在（DKMS 编译要用）
ls -d /usr/src/linux-headers-$(uname -r)
# 没有就装： sudo apt install linux-headers-$(uname -r) dkms build-essential

# 3) 别让 nouveau 占着卡
lsmod | grep nouveau     # 应该没有输出

# 4) 磁盘空间
df -h /                  # 至少留 3 GB
```

驱动文件建议放到 `/var/tmp`（有 216 GB 空间，不会被定时清理得太快）：

```bash
sudo cp NVIDIA-Linux-aarch64-580.196.07.run /var/tmp/
sudo chmod 755 /var/tmp/NVIDIA-Linux-aarch64-580.196.07.run
```

---

## 2. 正式安装

```bash
sudo sh /var/tmp/NVIDIA-Linux-aarch64-580.196.07.run \
  --silent --dkms \
  --no-drm --no-opengl-files --no-x-check \
  --no-distro-scripts --no-rebuild-initramfs --skip-module-load
```

跑完会看到一条预期内的警告，**不是错误**：

```
WARNING: The nvidia-drm module will not be installed.
         As a result, DRM-KMS will not function with this installation.
```

大约 2~4 分钟（12 核编译 nvidia.ko，产物 110 MB）。

### 每个参数在干什么

| 参数 | 作用 | 省的后果 |
|---|---|---|
| `--no-drm` | 不编译 nvidia-drm，不生成第二个 DRM 卡 | 合成器可能把显示切到独显 → 黑屏 |
| `--no-opengl-files` | 不动 libGL / libEGL / libGLX / glvnd | ARM 上系统 libEGL 被替换 → 桌面起不来 |
| `--no-rebuild-initramfs` | 不重建 initrd | 引导文件被改，启动阶段加载 nvidia 更易挂 |
| `--no-distro-scripts` | 不跑发行版钩子 | 同上，附带少改系统状态 |
| `--skip-module-load` | 装完不自动加载模块 | 出问题时会直接卡在安装过程中 |
| `--dkms` | 注册到 DKMS | 内核升级后模块不会自动重编 |
| `--silent` | 不交互 | —— |
| `--no-x-check` | 跳过 X 运行检查 | 本机是 Wayland，检查会报错中断 |

---

## 3. 装完立刻验证（先别重启）

```bash
# a) DKMS 注册成功
dkms status | grep nvidia
# nvidia/580.196.07, 6.6.89-6-sky1, aarch64: installed

# b) 关键：图形栈没被动过
ls /usr/share/glvnd/egl_vendor.d/     # 只应该有 50_mesa.json
glxinfo -B | grep Device              # 应仍是 zink Vulkan (Mali-G720)

# c) 手动加载模块（能跑通才说明驱动和这张卡能对上）
sudo modprobe nvidia && sudo modprobe nvidia-uvm

# d) 看卡
nvidia-smi
# 期望：NVIDIA TITAN V | 580.196.07 | 12288MiB | 42C
```

内核日志里这两行是**正常提示**，不代表失败（CIX P1 不在 NVIDIA 的 ARM64 认证列表里）：

```
NVRM: CPUID: unknown implementer/part 0x41/0xd81.
The NVIDIA GPU driver for AArch64 has not been qualified on this CPU
```

---

## 4. 本机额外做的两个保险

### 4.1 模块不在开机时加载

`/etc/modprobe.d/zz-nvidia-noauto.conf`

```
blacklist nvidia
blacklist nvidia-modeset
blacklist nvidia-uvm
blacklist nvidia-drm
```

→ 开机引导全程不碰 NVIDIA，`modprobe nvidia` 手动加载不受影响。

再由 `/etc/systemd/system/nvidia-compute.service`（`After=multi-user.target`）在
**桌面起来之后**再 `modprobe nvidia / nvidia-uvm`，加载慢也拖不累启动。

### 4.2 防止核显被“自动切换”掉

镜像自带 `/usr/bin/graphics-switch.sh`（`graphics-switch.service`，原 `Before=gdm.service`）
逻辑是：**核显上没检测到显示器、但 lspci 看到 NVIDIA 时，会禁用 CIX 驱动并把显示管理器切成 Xorg-only** → 黑屏。

已加 `keep-cix-graphics.service`（`After=graphics-switch.service` `Before=gdm.service`）
强制拨回「核显 + Wayland」。

> **2026-11-06 更新**：登录管理器已从 GDM 换成 **SDDM**，上面两个 unit 的 `Before=gdm.service`
> 已改成 **`Before=display-manager.service`**（GDM 不再启动时原约束会失效）。
> 若开机时发现显示被切到独显或 Xorg-only，先查这两个 service 和
> `systemctl status graphics-switch keep-cix-graphics`。

不想要：`sudo systemctl disable --now keep-cix-graphics.service`

---

## 5. 上次为什么会“装完开不了机”

默认 `./NVIDIA-Linux-aarch64-580.196.07.run` 会做三件危险的事：

1. **装 nvidia-drm** → 多一个 DRM 卡，合成器/GDM 有机会把显示挪到独显；
2. **覆盖 glvnd 的 EGL/GLX 文件** → ARM 上系统 libEGL 被换成 NVIDIA 的，
   mutter / KWin 初始化 EGL 失败 → 系统其实起来了，但没有图形，看起来就是开不了机；
3. **重建 initramfs** → nvidia 模块进 initrd，在更早的阶段加载，出问题更难救。

再加上 `graphics-switch.sh` 那个“看到 NVIDIA 就切 Xorg”的逻辑，三选一都能黑屏。
上面的参数把这三条全掐掉了。

---

## 6. 卸载 / 回滚

```bash
# 一条命令（脚本已备好）
sudo /root/nvidia-rollback.sh
```

等价的手动操作：

```bash
sudo nvidia-uninstall --silent
sudo rm -f /etc/modprobe.d/zz-nvidia-noauto.conf /etc/modprobe.d/nvidia*.conf
sudo systemctl disable --now nvidia-compute.service
sudo update-initramfs -u
sudo reboot
```

黑屏时怎么进去：

- `Ctrl+Alt+F3` 切 TTY 登录，或从别的机器 `ssh radxa@<本机IP>`（ssh 已启用）
- 登录后跑 `sudo /root/nvidia-rollback.sh`，重启即恢复

---

## 7. 内核升级之后

DKMS 会自动重编（前提是 `linux-headers-$(uname -r)` 在）。检查：

```bash
dkms status | grep nvidia
```

如果内核升级后模块没编出来，`nvidia-compute.service` 里的 `modprobe` 带 `-` 前缀，
失败也不会影响开机，只需重装一次驱动：

```bash
sudo sh /var/tmp/NVIDIA-Linux-aarch64-580.196.07.run --dkms --no-drm --no-opengl-files ...
```

---

## 8. CUDA 版本注意

TITAN V 是 **Volta（sm_70）**，而 **CUDA 13 起已不再支持 Volta**。

- 装 PyTorch 用 **cu121 / cu126** 的轮子
- 别装 CUDA 13 工具链（会报 `no kernel image is available for execution on the device`）
- `nvidia-smi` 显示的 `CUDA Version: 13.0` 只是“驱动最高支持”，不代表你的卡能用 13

---

## 9. 快速自检清单

| 检查 | 命令 | 期望 |
|---|---|---|
| 卡被识别 | `nvidia-smi -L` | `GPU 0: NVIDIA TITAN V` |
| 显示仍在核显 | `glxinfo -B \| grep Device` | `zink Vulkan ... Mali-G720` |
| 没有多余 DRM 卡 | `ls /sys/class/drm \| grep -c '^card'` | 5 |
| 桌面正常 | `pgrep -x kwin_wayland` | 有输出 |
| 输入法正常 | `pgrep -x fcitx5` | 有输出 |
