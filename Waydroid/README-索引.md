# Waydroid 文档索引（读之前先看这页）

> 这个文件夹是 **Waydroid 在 Orion O6 上跑通的完整历史**（2026-11-01 ~ 11-03，v1 → v10）。
> 结论已经落地：**能启动、能看 B 站、玩不了 3D 游戏**，机主决定**保留不动**。
> 这里的东西只有两种情况会用到：① 想再修 3D；② 换机器要重建。

## 0. 一句话

Waydroid 的 **HWC（硬件合成器）不是在这台 O6 上编的**，是在**另一台 x86 编译机**上编的 ——
AOSP 13 全树 + 补丁 + stride 调试，整个过程约两天。目标机只负责装 `.so` 和验证。

## 1. 两台机器

| | Orion O6（目标机） | 编译机 |
|---|---|---|
| 硬件 | CIX P1，12×A720/A520，Mali-G720，15 GB，238 GB NVMe | **AMD EPYC 7B13，128 线程，83 GB** |
| 系统 | Debian 12 arm64 | Ubuntu x86_64 |
| 关键 | `/dev/mali0`（kbase，**无 DRM render node**） | AOSP `android-13.0.0_r83`，**103 GB** 源码树 |

## 2. 为什么麻烦（实测记录）

1. **要改 AOSP 的 HWC**：`hardware/waydroid/hwcomposer`，让 CIX 的 ARM gralloc + Mali dmabuf 能被正确处理；
2. **补丁必须按顺序打**：`patches_exp.py → patches_arm.py → patches_arm_stride.py`。
   只跑前两步会退回 `stride=0`，窗口直接坏掉 —— 这是最容易踩的坑；
3. **stride 是核心参数**：最终 `stride=5120`，配合 KWin 走**零拷贝 Mali dmabuf**，
   否则满屏 `importing dmabufs failed`；
4. **构建规模**：`m -j128 hwcomposer.waydroid`，产物 `.so` 约 **489,992 B**，
   SHA256 必须与目标机已装版本一致才算构建树干净；
5. **包管理混乱**：`-exp` / `-arm` / `-arm-stride` / `-mali` 四份包并存，
   还有一次 U 盘上的 `out-waydroid-mali.tar.gz` 与 handover 里的 SHA 对不上，得重新定版。

## 3. 文档怎么读

| 文件 | 用途 |
|---|---|
| `Waydroid-交接文档-v10.md` | **最终版**，先看这份（含两台机器、现状、验收） |
| `Waydroid-编译机-交接清单.md` | **给编译机的操作清单**：定版、补丁顺序、干净重建、静态验收 |
| `Waydroid-交接文档-v9.md` | 倒数第二版，细节最多（3D 尝试、性能数据） |
| `v2 ~ v8` | 演进过程，只在追查某个结论的来历时看 |
| `Waydroid-交接文档.md` | 最早那版 |

## 4. 产物在哪

| 文件 | 大小 | 说明 |
|---|---|---|
| `../out-waydroid-hwc-arm-stride.tar.gz` | 229 KB | **当前版 HWC**（stride=5120，已装在目标机） |
| `../out-waydroid-mali.tar.gz` | 21 MB | Mali GPU 栈（dmabuf/gralloc 相关库） |

**不在交接包里、但必须留在机器上的**（`Waydroid/Waydroid-handover/`，共 431 MB）：

| 文件 | 大小 | 说明 |
|---|---|---|
| `vendor_a.img` | 334 MB | Waydroid 的 Android vendor 镜像，重装用 |
| `vendor-20261022.zip` | 74 MB | 上面那个镜像的来源包 |
| `cix_gralloc/`、`configs/`、`install_waydroid.sh`、`lmkd_stub.c`、`lp_extract.py` | ~2 MB | 安装脚本与 CIX gralloc 源码 |

交接包只带文档（`tar --exclude` 排除了这个目录），避免包体积到 240 MB。

目标机上已装位置：`/var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so`

## 5. 3D 为什么还是不行

HWC 通了、窗口能显示，但 **Android 的 3D 渲染要 DRM render node**，而这块板子的 Mali 只有
`/dev/mali0`（kbase 私有栈），没有 `/dev/dri/renderD128` 属于 GPU 的节点。
所以 Waydroid 里的 3D 游戏跑不起来 —— 这是硬件/驱动限制，不是配置问题。
详细论证见 `../OrionO6-Waydroid-3D-操作全记录.md`。

## 6. 结论

**能用（2D / 视频），不值得再投入（3D）。** 机主已决定保留现状，不要再折腾。
