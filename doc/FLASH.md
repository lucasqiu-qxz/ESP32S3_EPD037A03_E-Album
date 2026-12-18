# 构建、烧录与排查

已通过原生 USB 对 ESP32-S3 N16R8 实物烧录，确认 16 MB Flash、8 MB PSRAM、LittleFS 挂载和 JD7601 刷新信号。实物已显示完整竖幅日景，接头朝右。整刷阶段约 29 秒，另需传输时间。先按[八线接法](WIRING.md)确认接口。

## 环境

用 VS Code + PlatformIO IDE 打开本项目根目录。Arduino 框架、板型和依赖位于 [platformio.ini](../platformio.ini) 与 [boards/album-s3-n16r8.json](../boards/album-s3-n16r8.json)。首次构建需要联网下载，缓存独立放在 `.pio/core`。本机验证使用 PlatformIO Core 6.2.0、espressif32 6.12.0、Arduino-ESP32 2.0.17、ArduinoJson 7.4.2、esptool 4.9.0。无需安装 TFT_eSPI。

在项目根目录的 PowerShell 里执行以下命令。若已在 PlatformIO 终端，可将 `& $pio` 换为 `pio`。

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
& $pio --version
& $pio run -e album-usb
& $pio run -e album-usb -t buildfs
```

以上只构建文件，不访问串口。根据实际连接选择环境，后续命令统一替换为同一个环境。普通固件已支持手机和串口。

| Type-C 口（元件面朝自己） | 标准版 | 外接 FT62xx |
| --- | --- | --- |
| 左侧 USB，原生 USB-Serial/JTAG，VID:PID 为 303A:1001 | `album-usb`（默认） | `album-touch-usb` |
| 右侧 COM，板载转串口芯片接 UART0 | `album` | `album-touch` |

```powershell
& $pio run -e album-usb -e album-touch-usb -e album -e album-touch
```

| 参数 | 配置 |
| --- | --- |
| MCU | ESP32-S3，240 MHz |
| 存储 | 16 MB Flash、8 MB OPI PSRAM，Arduino 内存布局 `qio_opi` |
| 显示 | 480 × 720，SPI 模式 0，默认 10 MHz，MSB 优先，整帧 172800 字节 |
| 烧录和日志 | esptool 460800，串口监视器 115200 |
| 文件系统 | LittleFS，使用 `spiffs` 分区标签，起点 `0x610000`，大小 `0x9E0000` |

[分区表](../partitions.csv)为两个 3 MiB 应用槽预留空间，没有启用网络 OTA。构建产物位于 `.pio/build/<环境名>/`，包括 `bootloader.bin`、`partitions.bin`、`firmware.bin` 和单独构建的 `littlefs.bin`。PlatformIO 会处理引导程序和偏移。不要把单独的应用镜像直接写到地址 0。

## 联网方式

- **热点模式**保留空的 `WifiName`。连接 `E-Album` 后打开 `http://192.168.4.1/`，输入访问码即可控制。建议首次在串口发 `?`，直接收藏带 `#` 访问码的完整网址。以后重启可复用密码和书签。冷启动后手机网页首次打开日历时会为尚未校时的设备设置时间，也可点“校时”主动同步。没有互联网时气温留空。
- **日历自动校时和天气**需要 2.4 GHz Wi-Fi。复制下面的示例文件，然后在本地填写 Wi-Fi 名称、密码、经纬度和城市，再编译。默认示例使用深圳和中国标准时间。更换地点时要同时更新名称、经纬度和 POSIX 时区。Wi-Fi 连接失败每 30 秒重试，串口和外接触控仍可用。

```powershell
if (!(Test-Path -LiteralPath src\LocalConfig.h)) {
    Copy-Item -LiteralPath src\LocalConfig.example.h -Destination src\LocalConfig.h
}
```

### 固定热点密码和控制网址

默认固件首次使用时会为每块板生成独立的热点密码和访问码，保存到 NVS。正常重启和只更新程序时保留，擦除 NVS 后会重新生成。若串口提示 NVS 不可用，自动生成的值将无法保留。

要指定自己的值，在本机 `src/LocalConfig.h` 里取消以下两项的注释并填写，重新编译和上传应用。旧配置文件可将这两项直接添加在 `#pragma once` 后。设置只影响本机编译的固件。

| 配置项 | 用途 |
| --- | --- |
| `ALBUM_AP_PASSWORD` | 热点密码，8 至 63 字节。路由器的密码单独填在 `WifiPassword` 中 |
| `ALBUM_ACCESS_KEY` | 16 位十六进制访问码。要保留已有书签，可填入原网址 `#` 后的 16 个字符 |

非空配置优先于 NVS 保存的值。留空或删除对应配置会恢复板上的自动生成值。热点模式固定地址为 `192.168.4.1`。家庭 Wi-Fi 模式的 IP 由路由器分配，若需固定可在路由器为设备保留地址。

本地配置、个人照片、`private/` 和构建产物已排除在 Git 之外。含 Wi-Fi 配置的固件、链接和二维码都应妥善保管。切勿将密码填写到受版本管理的示例文件。

## 实物到位后的首次烧录

1. 断电完成接线检查。只连接一个 Type-C 数据口。列出端口，通过插拔比对找到新增的端口号。把下文的 `COM8` 替换为实际号码。
2. 关闭占用该串口的监视器。对**全新空板**按顺序写入程序和初始文件系统。若板上已有数据，请先确认分区和备份。**每次执行 uploadfs 都会把板上的照片替换成当前 data 目录的内容。** 日常更新代码只用 `upload`。
3. 若先写入应用，等屏幕结束整刷再进行下一次烧录。初始化文件系统后打开监视器，发 `?` 查看运行状态。退出监视器可按 Ctrl+C。

```powershell
& $pio device list
$port = 'COM8'
$target = 'album-usb'
& $pio run -e $target -t upload --upload-port $port
# Wait for the first display refresh before resetting the board again.
# Only on a blank board or when deliberately replacing the photo collection
& $pio run -e $target -t uploadfs --upload-port $port
& $pio device monitor -e $target -p $port -b 115200
```

首次没写入文件系统时，设备显示两张内置风景中的第一张。固件不会因挂载失败主动格式化。等串口出现 `EPD idle` 后再复位或断电，避免中途打断整屏刷新。

## 已有照片时更新固件

网页随应用一起写入。保持原分区表，用 `upload` 更新即可，跳过 `uploadfs`。等整屏刷新结束，关闭串口监视器后在项目根目录执行。

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e album-usb -t upload --upload-port COM8
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/device.py COM8 status --wait --access
```

如果 USB 还在重新枚举，稍等几秒再运行第二条命令。从每次重启更换密码的旧版升级时，若手机记住了旧密码，可先忽略原热点再连接，随后收藏完整网址。打开网页后，看到“刷新设置”、选图后能切换三种预览，即已加载新版。

## 电脑端点屏

关闭正在占用串口的监视器后，可用 [device.py](../tools/device.py) 自动等待刷新。它使用 PlatformIO 附带的 pySerial。默认隐藏设备密码。校时使用电脑当前的 Unix 时间戳，板上按配置时区显示。

```powershell
$python = "$env:USERPROFILE\.platformio\penv\Scripts\python.exe"
& $python tools/device.py COM8 status
& $python tools/device.py COM8 status --access
& $python tools/device.py COM8 next --wait
& $python tools/device.py COM8 calendar --sync --wait
& $python tools/device.py COM8 album --wait
```

`panel=idle` 表示传输和等待已结束。`refresh_busy=1` 表示本帧收到刷新忙信号，`refresh_ms` 为该阶段的毫秒数。控制器在刷新后进入休眠，此时仅看 `busy_pin` 不能判断是否刷新成功。`uptime_ms` 用于判断板子有没有重新启动。

`frames` 记录本次启动后发起的整刷次数。`frame_ms` 是最近一次检测到 BUSY 的整帧耗时，含传输和控制器等待，尚无测量时为 0。日历内部在首次测量前按 29.5 秒估计。`calendar_min` 为当前日历间隔，0 表示仅手动。串口 `clock` 为设备当前时间，屏上显示的是本轮完成时的估计时间。

`retained_boot=1` 表示本次启动沿用了屏上的照片。刚启动时若同时看到 `frames=0`、`frame_ms=0`、`refresh_busy=0`，说明没有执行整刷。使用新固件完整显示一张已上传的照片后，等 `panel=idle` 再复位。以 02 号照片为例，复位后执行 `& $python test/retained.py COM8 2` 验证零整刷启动。详细原理见[重启时保留画面](ALBUM.md#重启时保留画面)。

### 整刷计时

用 `status --wait` 在空闲状态读数。以下为本机同一张 01 号照片的实测，时间从驱动开始复位算起，到控制器休眠结束。手机上传、保存文件和准备图像不计入 `frame_ms`。

| 配置 | 传图 `transfer_ms` | 显色 `refresh_ms` | 整帧 `frame_ms` |
| --- | ---: | ---: | ---: |
| 2 MHz，分块间有延时 | 旧版未单独计时 | 28745 ms | 29981 ms |
| 4 MHz，分块间连续传输 | 362 ms | 28744 ms | 29501 ms |
| 10 MHz，当前默认 | 153 ms | 未单独记录 | 29309 ms |

驱动重排并写完 172800 字节后只发一次 `0x12`，没有先刷一张空白图。显色时屏幕内部可能多次变色，需等 BUSY 释放后才能关电或开始下一帧。不同温度、屏幕批次的耗时会变化。参考[同型号的 SPI 调试说明](https://lingflux.com/en/experiments/esp32/esp32-epd037a02-jd7601-hello-agenda-photo/)和[合宙 JD7601 波形说明](https://docs.openluat.com/osapi/core/epd/)。

若只想显示指定照片，请用[直接显示](ALBUM.md#直接显示指定照片)跳过其他编号。串口发 `r` 会强制整刷，即使画面相同也会执行。对照数据见[整刷实测报告](REFRESH.md)。

## 首次验收顺序

| 操作 | 预期表现 |
| --- | --- |
| 启动并发 `?` | 查看实际 Flash / PSRAM、当前页面、相册序号、`fs=1`、设备地址及访问码 |
| 发 `b` | 竖放后从上至下应为黑、白、黄、红、蓝、绿 |
| 发 `a`，然后发 `n`、`p` | 无照片时看到日景、夜景切换，检查帆船朝向和边缘 |
| 发 `c` | 进入日历，核对时间、天气、日期和周几。未联网时用手机校时 |
| 手机发送一张照片 | 文件写完后自动切回对应照片，第二张选另一编号，滑动换图，重启检查保存 |
| 外接触控版 | 确认串口检测到 0x38，四向滑动和松手各触发一次 |
| 发 `r` | 在排除接线问题后重新初始化并刷新当前帧 |

分享串口日志前请遮盖热点密码和链接中 `#` 后的固定访问码。若书签泄露，请更换本地访问码后重新烧录应用，并更新书签。

## 常见问题

- **没有端口或没有日志**　核对插座、硬件 ID 和构建环境。原生 USB 需启用 USB CDC，选择 `album-usb`。烧录后等待 USB 重新枚举再打开端口，监视波特率为 115200。
- **USB 反复掉线**　若 `uptime_ms` 反复归零且 `reset=9`，表示上一次发生了欠压复位。先检查 USB 供电和线材，换短数据线并直连电脑的可靠供电口。不要关闭欠压保护。热点模式已将发射功率设为 8.5 dBm，优先近距离使用。
- **白屏且刷新仅约 10 毫秒**　GPIO13 接 DC。此版本 Arduino 核心在 S3 上将 FSPI 的 `MISO=-1` 回退到 GPIO13，务必先初始化 SPI，再设置 DC 输出。排查接线时也检查 CS、CLK 和 MOSI。
- **一幅图横向重复三次**　确认固件包含按列从下向上的重排。保留原有 `.e6` 文件，直接更新应用即可。
- **加速后有杂点或错行**　先检查 CLK、SDA 与地线，尽量用短线。若仍异常，在 [platformio.ini](../platformio.ini) 的 `[env]` 下，给 `build_flags` 另加一行缩进的 `-D ALBUM_SPI_HZ=4000000`，必要时降为 `2000000`。只需重新上传应用。用串口 `?` 检查 `spi_hz`，再发 `r` 强制重绘。
- **日历频繁闪动**　先看串口的 `frames`。同一次整刷可能闪动多次，实测约 30 秒，计数只增 1。若计数持续增加，网页“刷新设置”可选每 5 分钟或仅手动，保存后查看 `calendar_min`。如果计数反复回到 1，请检查供电和复位原因。详见[日历刷新](ALBUM.md#日历刷新)。
- **网页预览偏色**　选图后用“原图”看构图和颜色。“墨水屏模拟”近似显示纸面效果，“六色像素”用于检查抖动点。三种视图发送同一份数据。若看不到切换按钮，请先用最新串口链接重新打开页面。
- **Connecting 超时**　按住 BOOT，按一下 RST 后松开 RST，再松开 BOOT，重试上传。若传输不稳定，可在 ini 将 `upload_speed` 调为 115200。完成后再按 RST。
- **PSRAM allocation failed**　核对模组确为 N16R8，查看启动日志中的 PSRAM 容量。不要直接使用默认 N8 板型构建。
- **No BUSY pulse after DRF**　触发显色后 150 ms 内没有采到忙信号。程序完成关电、休眠后报告 `panel=fault`，本帧不计成功。检查 GPIO11 和 GPIO13 接线后，串口发 `r` 重试。
- **BUSY timeout**　持续忙超过 60 秒，驱动停发命令。断电后先看 GPIO11、3V3、GND，再看 DC、RST、CS、CLK 和 SDA。记录超时的 stage 和串口日志。排查后用 `r` 重试。
- **网页打不开**　检查手机留在无互联网的热点或同一局域网，关闭访客隔离，输入完整的 `http://` 地址。若更换过访问码或路由器分配的地址有变化，在串口发 `?` 核对链接。设备未配置 HTTPS，仅在可信局域网内使用，不做公网转发。
- **时间或温度为空**　核对 Wi-Fi、NTP、DNS、经纬度和能否访问 Open-Meteo。TLS 校验证书需要有效时间，先用手机校时可帮助定位故障。天气首次失败 2 分钟后重试。
- **LittleFS not mounted**　检查是否已写入匹配分区表的文件系统。已有照片时先确认分区和备份，再考虑重建。

## 无硬件回归

在根目录准备可写的 `.pio` 目录和 C++11 编译器。例子使用 g++，也可用 `zig c++`。预览脚本需要 Pillow，浏览器测试需要 Playwright 和本地 Edge。它们不参与固件编译。

```powershell
New-Item -ItemType Directory -Path .pio -Force
g++ -std=c++11 -Isrc test/host.cpp src/Album.cpp src/Renderer.cpp src/Artwork.cpp -o .pio/host.exe
& .\.pio\host.exe
g++ -std=c++11 -Itest/fakes -Isrc test/panel.cpp src/Panel.cpp -o .pio/panel.exe
& .\.pio\panel.exe
python -m pip install Pillow playwright
python tools/preview.py
python test/browser.py
```

第一组检查日历跨分钟、最短阅读时间、手动更新、计时器回绕、翻页、手势、色码、天气过期和旋转，输出四张真实帧缓冲到 `.pio`。第二组模拟 SPI 默认引脚和 BUSY，检查 DC 方向、命令、全部像素的扫描顺序、超时和重试。脚本在本地生成 PNG，再通过模拟设备接口验证原图颜色、预览切换、发送数据、刷新设置和滑动控制。外接触控和实际显色仍需配合实物验收。
