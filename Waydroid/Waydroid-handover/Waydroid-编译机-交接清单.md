# 给编译机的交接清单（Waydroid / Orion O6）

- 版本：2026-11-03 03:25
- 目标机：Orion O6 上的 Waydroid 已经**功能完成**：
  `out-waydroid-hwc-arm-stride` 已装，`stride=5120`，零拷贝 dmabuf，窗口
  `Waydroid|1280x720` 正常。
- 编译机剩下的不是“修功能”，而是：**定版、可复现、可交接**。

---

## 1. 源码定版

```bash
cd /run/media/yjsp/西数sn550/android编译/aosp13/hardware/waydroid
git commit -am "wy-arm-stride: CIX ARM handle + byte_stride"
git tag wy-arm-stride-20261103
git rev-parse HEAD
```

记录到 `BUILD-INFO.txt`：

- AOSP revision：`android-13.0.0_r83`
- 当前 HWC commit
- CIX gralloc commit（`a8fe1d9` 或实际值）
- clang 版本
- 构建命令、时间

## 2. 补丁顺序固化

当前可用顺序：

```
patches_exp.py
patches_arm.py
patches_arm_stride.py
```

**风险**：只跑 `patches_arm.py` 会退回 `stride=0`，窗口又坏。

必须二选一：

- 推荐：把 `patches_arm_stride.py` 合并进 `patches_arm.py`，只留 `patches_final.py`
- 或在 `BUILD-QUICKSTART.md` 里写死三步，并把脚本改名成 `stage1/2/3`

## 3. 干净重建

```bash
source /run/media/yjsp/西数sn550/android编译/aenv.sh
cd aosp13/hardware/waydroid/hwcomposer
python3 patches_final.py        # 或 exp -> arm -> stride
m -j128 hwcomposer.waydroid

ls -l out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so
sha256sum out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so
file out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so
```

验收：

- 大小约 **489,992 B**
- `ELF 64-bit LSB shared object, ARM aarch64`
- SHA256 与 Orion 上已装版本一致：
  `/var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so`

不一致就说明构建树/补丁状态不同，先查清楚再打包。

## 4. 最终包

只保留一个当前版：

| 包 | 状态 |
|---|---|
| `out-waydroid-hwc-arm-stride.tar.gz` | 当前版 |
| `out-waydroid-hwc-arm.tar.gz` | 历史（stride=0） |
| `out-waydroid-hwc-exp.tar.gz` | 历史 |
| `out-waydroid-hwc-debug.tar.gz` | 历史 |
| `out-waydroid-mali.tar.gz` | GPU 栈；确认哪份 canonical |

注意：U 盘 02:56 的 `out-waydroid-mali.tar.gz`（`8094dee9...7411`）和
handover 旧包（`c40a49a8...059b`）不一致。需要重打或明确选一份，
写进 `MANIFEST.sha256` / `BUILD-INFO.txt`，旧的删掉或改名 `*-old.tar.gz`。

最终 HWC 包至少包含：

- `files/vendor/lib64/hw/hwcomposer.waydroid.so`
- `install.sh` / `uninstall.sh` / `knob.sh` / `diag.sh`
- `README.md`（最终状态）
- `source/patches/0001-arm-handle-and-stride.patch`
- `source/patches_final.py`（或三脚本 + 顺序说明）
- `BUILD-INFO.txt`
- `MANIFEST.sha256`（`sha256sum -c` 全 OK）

## 5. 静态验收

```bash
tar -xzf out-waydroid-hwc-arm-stride.tar.gz
cd out-waydroid-hwc-arm-stride
sha256sum -c MANIFEST.sha256
file files/vendor/lib64/hw/hwcomposer.waydroid.so
readelf -h files/vendor/lib64/hw/hwcomposer.waydroid.so | grep -E "Class|Machine"
readelf -d files/vendor/lib64/hw/hwcomposer.waydroid.so | grep NEEDED
strings files/vendor/lib64/hw/hwcomposer.waydroid.so | grep -E "wy-arm|wy-exp" | head
```

安装/卸载沙箱（如有 Waydroid 目录）：

```bash
sudo ./install.sh
sudo ./knob.sh set wy_force_shm 1
sudo ./knob.sh clear
sudo ./uninstall.sh
sudo ./uninstall.sh     # 幂等
```

检查无残留 `wy-*` prop / overlay `.so`，`waydroid_base.prop` 能还原。

## 6. 文档收尾

- `README.md` 从“exp/arm 待验证”改成“stride 最终版已实测”
- 删除/标注旧结论：
  - `wy_gralloc_gbm` 不是最终修法
  - `wy_force_shm` 只是保底
  - `out-waydroid-hwc-exp` / `-arm` 是历史
- 写 `BUILD-INFO.txt`：
  - 源码路径、commit、AOSP revision、clang 版本
  - 三条构建命令
  - 产物 size / SHA256
  - Orion 验收结果：`stride=5120`、窗口、无 `importing dmabufs failed`
- 写一页 `BUILD-QUICKSTART.md`

## 7. 可选

- 给 Waydroid 上游提 issue/PR（CIX ARM handle + `byte_stride`）
- Android 14 / AIDL V2 版本（未来路线）
- 给 KWin 接 `mali_buffer_sharing`（如果以后想绕开 dmabuf 导入）

---

## 验收清单

| 项 | 通过标准 |
|---|---|
| 源码定版 | commit/tag + AOSP revision 记录在 BUILD-INFO |
| 补丁顺序 | 新构建一条命令/一个脚本，不会漏 stride |
| 干净重建 | `.so` ~489,992 B，SHA256 与 Orion 已装一致 |
| 最终包 | `sha256sum -c` 全 OK，旧包标历史 |
| 静态检查 | aarch64、符号/依赖正确、无绝对构建路径 |
| 安装/卸载 | 沙箱往返幂等，无残留 |
| 文档 | README/BUILD-INFO/QUICKSTART 一致，无过时结论 |
