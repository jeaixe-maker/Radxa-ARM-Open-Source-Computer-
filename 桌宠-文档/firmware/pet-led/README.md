# PetLED —— 桌宠灯带固件（ESP32-S3，USB 串口）

自研极简固件，替代 WLED：**电脑通过 USB 串口直接发颜色**，不依赖网络。

## 接线

![接线图](../../docs/images/board-wiring-esp32s3.jpg)

```
ESP32-S3                       灯带 / 棱镜4Pro ARGB
────────                       ───────────────────
GPIO38 ───(330Ω 可选)──▶ DIN
GND    ─────────────────  GND   ← 三处共地（ESP32 / 灯带 / 5V 电源）
                               5V ← 独立 5V 电源 ≥3A（不要从开发板取电！）
```

- 数据脚可接**任意安全 GPIO**，默认 **GPIO38**
  - 避开：0/3/45/46（启动模式）、19/20（USB）、26~37（Flash/PSRAM）
  - 推荐：38、47、48、16、17、21
- **没有 330Ω 电阻也能直连**（短线、远离电源线）；出现闪烁再补 100~470Ω（1/4W 即可）
- 5V 一定要独立电源：144 颗全白约 4A，开发板 USB 供不起（这是旧方案闪烁的根因）

## 编译与烧写

**用 COM 口（CH343）**：插上即 `/dev/ttyACM0`（`1a86:55d3`），不用按 BOOT，自动复位最稳。
原生 USB 口（`303a:1001`）在这块板子上链路不稳（`error -71`），**不要用**。

```bash
# 一键：编译 + 烧写（走 COM 口）
tools/flash_petled.sh /dev/ttyACM0
```

或直接烧预先编译好的合并镜像：

```bash
.venv/bin/python -m esptool --chip esp32s3 -p /dev/ttyACM0 -b 460800 \
  --before=default-reset --after=hard-reset \
  write-flash 0x0 firmware/pet-led/build/pet_led.ino.merged.bin
```

编译参数：`esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc`
（FastLED 3.10.9；Adafruit_NeoPixel 会栈溢出，已弃用）

串口权限：`/etc/udev/rules.d/99-ch343.rules`（1a86 → 0666）已装，免 sudo

## 串口协议（115200，一行一条）

| 命令 | 回复 | 说明 |
|---|---|---|
| `RGB r g b bri` | `OK` | 设置颜色+亮度，如 `RGB 255 150 60 200` |
| `OFF` | `OK` | 关灯 |
| `STATE` | JSON 一行 | 当前状态 |
| `PING` | `PONG` | 存活 |

固件**同时监听**：
- **USB CDC** → 原生 `USB` 口（`/dev/ttyACM0`）
- **UART0** → `COM` 口（CH343 桥，`/dev/ttyUSB0`）

两个口都能发命令，随便用哪个；插电脑的那个口同时给板子供电。

## 接到桌宠

```bash
# state/led.json
{"transport": "serial", "serial": "auto", "count": 144, "fps": 8}
```

`auto` 会优先 `/dev/ttyUSB*`（COM 口），没有再用 `/dev/ttyACM*`（原生 USB）。

## WiFi（可选）

固件也带 WiFi/HTTP/OTA，但**默认不需要**。想用的时候在 `state/led.json` 里
存过 ssid/pass 后板子会自己连，提供 `POST /rgb`、`GET /state`、ArduinoOTA。

## 固件实现说明

- LED 驱动：**FastLED 3.10.9**（IDF5 的 RMT5 后端）
- 踩过的坑：
  - `Adafruit_NeoPixel` 在 ESP32 上把 `led_data[144*24]` 放在**栈上（约 27KB）**，
    而 Arduino loopTask 栈只有 8KB → `Stack canary watchpoint triggered` 重启循环。
  - FastLED **3.7.8** 与 IDF5 的 RMT 驱动冲突（`driver_ng is not allowed to be used with the legacy driver`），
    升级到 **3.10.9** 解决。
- 编译产物约 1.02MB（77% Flash）。

## 常见问题

| 现象 | 处理 |
|---|---|
| 灯不亮 | GND 共地？5V 供上？DIN 接的是 GPIO38？ |
| 颜色不对 | 固件是 GRB；RGB 灯带改 `NEO_GRB` → `NEO_RGB` 重烧 |
| 一直闪 | 供电不足，换独立 5V 电源 + 加粗线 |
| 串口没反应 | 换另一个 USB-C 口；`ls /dev/ttyUSB* /dev/ttyACM*` |
