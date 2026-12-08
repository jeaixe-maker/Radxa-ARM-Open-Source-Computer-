# 二手 Tesla V100 购买与验收清单（2026-12-01）

> 用途：给 Orion O6（ARM64）换掉 TITAN V 用。V100 无显示输出，桌面显示仍走 Mali，不影响系统。
> 驱动：本机 NVIDIA 580 分支已支持 Tesla V100（和 TITAN V 同驱动、同 sm_70，自编译的 torch 可直接复用）。

## 0. 先明确预期

| 项 | TITAN V（现有） | V100 16GB PCIe | 结论 |
|---|---|---|---|
| FP16 张量算力 | ~110 TFLOPS | ~112 TFLOPS | 基本持平 |
| 显存带宽 | 653 GB/s | **900 GB/s** | +38% |
| 显存 | 12G | 16G | +4G |
| 预计 TTS 提速 | — | **1.1~1.3×** | 别期待翻倍 |
| 预计 ASR 提速 | — | ~1.0~1.1× | 瓶颈不在 GPU |

> 如果目标是"算力翻倍"，V100 达不到；它买的是 **16G HBM + 更高带宽 + 原厂 Tesla 稳定性**。

## 1. 型号怎么选

1. **首选：V100 16GB PCIe**（250W、双 8pin、被动散热）
   - 直接插本机 x16 槽，不需要转接卡；
   - 二手参考价：**¥2000~3500**。
2. **不要 SXM2**（16G SXM2 更便宜，但要 SXM2→PCIe 转接卡 + 自己搞定散热/供电，翻车点多）；
3. 32GB 版只有 SXM2（或极 rare 的 PCIe 32G，很贵），要转接，风险更高。

## 2. 买前问卖家（闲鱼必问）

- [ ] 实物照片：正面/背面/接口/序列号标签
- [ ] 明确是 **PCIe 版**（不是 SXM2）
- [ ] `nvidia-smi -q -d ECC` 截图：
  - ECC Mode: **Enabled**
  - Volatile Uncorrected ECC: **0**
  - Aggregate Uncorrected ECC: **0**
- [ ] `nvidia-smi -q -d PCI` 截图（看链路速率）
- [ ] 来源：矿卡 / 服务器拆机 / 自用？有无店保/多久？
- [ ] 是否支持 7 天无理由（闲鱼个人卖家通常不支持，能走验货宝最好）
- [ ] 价格红线：16G PCIe > ¥3800 就不值得（同价位二手 3090 24G 更划算）

## 3. 到货验收（全部用户态命令）

```bash
# 1) 卡是否识别
nvidia-smi -L
lspci -nn | grep -i nvidia

# 2) ECC 状态（关键！）
nvidia-smi -q -d ECC | grep -A6 "ECC Mode"
nvidia-smi --query-gpu=ecc.errors.corrected.volatile.total,ecc.errors.uncorrected.volatile.total --format=csv

# 3) 驱动/内核有没有报错
sudo dmesg | grep -iE "nvidia|Xid" | tail -20

# 4) 压力测试 20~30 分钟（gpu-burn；没有就装或写 cuda 死循环）
#    https://github.com/wilicc/gpu-burn  make && ./gpu_burn 1800
#    期间反复看：nvidia-smi -q -d ECC / 温度 / 功耗

# 5) 我们的 TTS 基准（到货后我提供脚本）
#    tools/tts_bench.py 对比 V100 vs TITAN V 的同一句话耗时
```

判断标准：

- ECC uncorrected **出现任何 1 次 = 退货**；
- 压测 30 分钟温度 ≤ 80°C、不降频、Xid 无报错；
- 显存 16384 MiB 完整识别。

## 4. 上机注意

- **供电**：250W，需要 2 根独立 8pin（不要一根线串两个口）；
- **散热**：V100 PCIe 是**被动散热**（无风扇），机箱里要加涡轮/导风罩，否则秒上 90°C；
- **显示**：V100 没有视频输出，显示器仍走 Mali（本机现在就这状态）；
- **系统**：不用改 BIOS/UEFI、不用刷固件，纯插卡 + 驱动即可。

## 5. 回退方案

- 保留 TITAN V，验收不满意随时换回（两者同驱动、同 sm_70，torch 不用重编）；
- 换卡前后跑一次 TTS 基准留档，就有真实对比数据。

---

_本清单只涉及用户态操作，不需要改 BIOS/UEFI/内核。_
