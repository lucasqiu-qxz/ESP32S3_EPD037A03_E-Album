# 接线指南 · EPD037A02

**先断开 USB 和其他电源。只接 3V3。** 本文对应实拍中的鱼鹰光电 3.7 英寸 E6 转接板和黑色双 Type-C 的 ESP32-S3 2025-V1.4，模组上印有 N16R8。GitHub 仓库名保留 A03，实物及本工程使用 A02。不要按效果图上的 C5 套件、裸屏排线或其他版本接线。

## 第一次连线

准备 8 根短杜邦线、支持数据传输的 Type-C 线。按两端实际针座选公母头。若屏端只有焊盘，先确认排针已焊好。不要掀开屏幕排线。

1. 开发板元件朝自己，天线在上，两个 Type-C 在下。下图左侧的丝印是排针旁的 GPIO 号。所有显示信号都在左排。
2. 墨水屏显示面朝自己，转到右上角 `UP` 箭头指向上方，排针在上边。正面从左到右看下表。背面观察时排列相反。
3. 先接公共地和 3V3，再逐根对照两端的**丝印**连接六根信号线。排线颜色没有统一定义。

| 屏端从左到右 | 接开发板左排丝印 | 信号方向与作用 |
| --- | --- | --- |
| BUSY | 11 | 屏 → S3，低电平表示忙，高电平可继续 |
| CS | 12 | S3 → 屏，片选 |
| DC | 13 | S3 → 屏，命令低、数据高 |
| RST | 14 | S3 → 屏，低有效复位，避开开发板的 RST 脚 |
| SDA | 15 | S3 → 屏，SPI MOSI，单向写入 |
| CLK | 16 | S3 → 屏，SPI SCK |
| 3V3 | 3V3 | 选左排顶部任一 3V3，严禁接 5Vin |
| GND | GND | 可选左排最下端 GND |

![开发板正面左排引脚及墨水屏正面八针排列，同色信号相连](pinout.svg)

4. 再核一次 3V3 与地，检查相邻引脚无短接。两个 Type-C 口只接一个。默认使用开发板正面左下的 **USB** 口，对应 USB-Serial/JTAG，构建环境为 `album-usb`。正面右下的 **COM** 口通过板载转串口芯片连接 UART0，对应 `album`。翻到背面观察时左右会对调。Windows 的 COM 编号由系统分配，不能用它判断插座类型。
5. 按[烧录说明](FLASH.md)准备固件。**显示时从上图的接线角度顺时针转 90°，把八针接头放在右边**。实测默认方向为竖幅，左上是蓝天，右上有红日，下方有帆船。可以发 `b` 检查色条，发 `a` 回相册。若外壳要求接头朝左，设置 `config::Rotate180 = true` 后重编。

照片原件留在本机的 `image/`，名称为 `ESP32-S3正面.jpg`、`ESP32-S3背面面.jpg`、`墨水屏正面.jpg`、`墨水屏背面.jpg`。上面已转录接线所需信息，公开仓库不含这些照片。

## 是否需要另接触控

现有 8 针全部用于供电和显示。[鱼鹰光电的 A02 规格页](https://github.com/osptek/display-epd-3.7inch-480x720/tree/main/versions/EPD037A02)未列触控控制器。按上表接好即可用手机页面滑动换图。直接在屏面滑动还需匹配屏幕有效尺寸、带独立控制器的透明触摸层。也可先用独立触控板测试手势。

选用自带必要上拉、复位电路和 **3.3 V 逻辑** 的 FT6236 / FT6206 I²C 模块时，使用 `album-touch-usb`（原生 USB）或 `album-touch`（UART0）。裸 FPC 不能直接接开发板。

| 触摸模块 | 开发板 | 备注 |
| --- | --- | --- |
| VCC / 3V3 | 3V3 | 先核对模块供电要求 |
| GND | GND | 与屏共地 |
| SDA | GPIO8 | 独立的 I²C 数据线 |
| SCL | GPIO9 | 独立的 I²C 时钟线 |
| INT | 留空 | 固件轮询 |
| RST | 依模块说明 | 要求模块自身能正常完成上电复位 |

默认以 100 kHz 轮询 7 位地址 `0x38`。串口应出现 `Touch 0x38 detected`。轴向不对时，在 [User_Setup.h](../src/User_Setup.h) 先调整 `SwapXY`，再调整 `MirrorX` 或 `MirrorY`。阈值 `SwipeDistance` 默认 48 个触控原始坐标单位。单指在 1.2 秒内完成动作并松手触发。轻点、多指、明显斜滑都忽略。触控硬件尚未实测。寄存器定义可对照 [FT62xx 驱动资料](https://github.com/adafruit/Adafruit_FT6206_Library)。

## 驱动核对依据

- [OSPTEK ESP32-S3 引脚表](https://github.com/osptek/display-epd-3.7inch-480x720/blob/main/examples/esp32s3-jd7601-spi-bringup/main/pin_map.h)和 [JD7601 示例](https://github.com/osptek/display-epd-3.7inch-480x720/tree/main/examples/esp32s3-jd7601-spi-bringup/main/screen_driver)来自鱼鹰光电，按 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 使用。本项目将其引脚、命令和颜色约定移植到 Arduino SPI，改为分块传输和状态机等待。
- [A02 规格书](https://github.com/osptek/display-epd-3.7inch-480x720/blob/main/versions/EPD037A02/datasheets/EPD037A02.pdf)的 BUSY 脚表与后续注释存在极性冲突。固件采用厂家 S3 可运行示例和引脚表的低忙高闲约定。每个等待阶段超时为 60 秒。超时后停发，先检查接线，排除故障后发 `r`。不要把 BUSY 短接到电源。
- [乐鑫 S3 参考开发板引脚说明](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.0.html)用于核对芯片功能。实拍板的插座位置以背面 COM、USB 丝印为准。本方案避开原生 USB 引脚、启动绑带脚和八线存储器相关引脚。
