# 构建、烧录与排查

**当前验证范围为电脑端编译和模拟测试。尚未给开发板上电、烧录或验证显色。** 先看[八线接法](WIRING.md)，后续调试先用普通版。

## 环境

用 VS Code + PlatformIO IDE 打开本项目根目录。Arduino 框架、板型和依赖位于 [platformio.ini](../platformio.ini) 与 [boards/album-s3-n16r8.json](../boards/album-s3-n16r8.json)。首次构建需要联网下载，缓存独立放在 `.pio/core`。本机验证使用 PlatformIO Core 6.2.0、espressif32 6.12.0、Arduino-ESP32 2.0.17、ArduinoJson 7.4.2、esptool 4.9.0。无需安装 TFT_eSPI。

在项目根目录的 PowerShell 里执行以下命令。若已在 PlatformIO 终端，可将 `& $pio` 换为 `pio`。

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
& $pio --version
& $pio run -e album
& $pio run -e album -t buildfs
```

以上只构建文件，不访问串口。普通固件支持手机和串口，外接 FT62xx 后在所有命令中将 `album` 改为 `album-touch`。两个环境可一起编译。

```powershell
& $pio run -e album -e album-touch
```

| 参数 | 配置 |
| --- | --- |
| MCU | ESP32-S3，240 MHz |
| 存储 | 16 MB Flash、8 MB OPI PSRAM，Arduino 内存布局 `qio_opi` |
| 显示 | 480 × 720，SPI 模式 0，2 MHz，MSB 优先，整帧 172800 字节 |
| 烧录和日志 | COM 口，esptool 460800，UART0 115200 |
| 文件系统 | LittleFS，使用 `spiffs` 分区标签，起点 `0x610000`，大小 `0x9E0000` |

[分区表](../partitions.csv)为两个 3 MiB 应用槽预留空间，没有启用网络 OTA。构建产物位于 `.pio/build/album/` 或 `.pio/build/album-touch/`，包括 `bootloader.bin`、`partitions.bin`、`firmware.bin` 和单独构建的 `littlefs.bin`。PlatformIO 会处理引导程序和偏移。不要把单独的应用镜像直接写到地址 0。

## 联网方式

- **开箱测试**可保留默认配置。上电生成临时热点 `E-Album`，串口可查看密码和带访问码的网址。无互联网时可在手机页面点“校时”，再按本机时钟运行。冷启动后需重新校时，气温留空。
- **日历自动校时和天气**需要 2.4 GHz Wi-Fi。复制下面的示例文件，然后在本地填写 Wi-Fi 名称、密码、经纬度和城市，再编译。默认示例使用深圳和中国标准时间。更换地点时要同时更新名称、经纬度和 POSIX 时区。Wi-Fi 连接失败每 30 秒重试，串口和外接触控仍可用。

```powershell
if (!(Test-Path -LiteralPath src\LocalConfig.h)) {
    Copy-Item -LiteralPath src\LocalConfig.example.h -Destination src\LocalConfig.h
}
```

本地配置、个人照片和构建产物已排除在 Git 之外。含 Wi-Fi 配置的固件同样应妥善保管。切勿将密码填写到受版本管理的示例文件。

## 实物到位后的首次烧录

1. 断电完成接线检查。连接标记 COM 的 Type-C 数据口。列出端口，通过插拔比对找到新增的端口号。把下文的 `COM7` 替换为实际号码。
2. 关闭占用该串口的监视器。对**全新空板**按顺序写入程序和初始文件系统。若板上已有数据，请先确认分区和备份。**每次执行 uploadfs 都会把板上的照片替换成当前 data 目录的内容。** 日常更新代码只用 `upload`。
3. 打开监视器，按一次 RST 看启动日志。退出监视器可按 Ctrl+C。

```powershell
& $pio device list
$port = 'COM7'
& $pio run -e album -t upload --upload-port $port
# Only on a blank board or when deliberately replacing the photo collection
& $pio run -e album -t uploadfs --upload-port $port
& $pio device monitor -p $port -b 115200
```

首次没写入文件系统时，设备显示两张内置风景中的第一张。固件不会因挂载失败主动格式化。等串口出现 `EPD idle` 后再复位或断电，避免中途打断整屏刷新。

## 首次验收顺序

| 操作 | 预期表现 |
| --- | --- |
| 启动并发 `?` | 查看实际 Flash / PSRAM、当前页面、相册序号、`fs=1`、设备地址及本次访问码 |
| 发 `b` | 竖放后从上至下应为黑、白、黄、红、蓝、绿 |
| 发 `a`，然后发 `n`、`p` | 无照片时看到日景、夜景切换，检查帆船朝向和边缘 |
| 发 `c` | 进入日历，核对时间、天气、日期和周几。未联网时用手机校时 |
| 手机发送一张照片 | 文件写完后自动切回对应照片，第二张选另一编号，滑动换图，重启检查保存 |
| 外接触控版 | 确认串口检测到 0x38，四向滑动和松手各触发一次 |
| 发 `r` | 在排除接线问题后重新初始化并刷新当前帧 |

网页地址包含临时访问码，重启后更换。串口日志中的热点密码、链接中 `#` 后的访问码都需要在对外分享前遮盖。

## 常见问题

- **没有端口或没有日志**　检查数据线和背面 COM 标记。确认系统识别到转串口芯片，按硬件 ID 选择对应驱动。监视波特率为 115200。
- **Connecting 超时**　按住 BOOT，按一下 RST 后松开 RST，再松开 BOOT，重试上传。若传输不稳定，可在 ini 将 `upload_speed` 调为 115200。完成后再按 RST。
- **PSRAM allocation failed**　核对模组确为 N16R8，查看启动日志中的 PSRAM 容量。不要直接使用默认 N8 板型构建。
- **BUSY timeout**　断电后先看 GPIO11、3V3、GND，再看 DC、RST、CS、CLK 和 SDA。记录超时的 stage 和串口日志。空闲提示只能说明程序结束了等待，仍需目视确认显色。
- **网页打不开**　检查手机留在无互联网的热点或同一局域网，关闭访客隔离，输入完整的 `http://` 地址。若重启过，重新发 `?` 获取新链接。设备未配置 HTTPS，仅在可信局域网内使用，不做公网转发。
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

第一组检查翻页、手势、色码、过期时间和旋转，输出四张真实帧缓冲到 `.pio`。第二组用模拟 SPI 和 BUSY 检查命令顺序、字节数、超时和重试。脚本在本地生成 PNG，再通过模拟设备接口验证网页。物理接线、供电、颜色、触控贴合及实际整刷耗时仍需在板上验证。
