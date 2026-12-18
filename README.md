# 纸上相册 · ESP32-S3 × EPD037A02

480 × 720 竖幅六色墨水屏相册。手机选图、预览、传到开发板，左右滑动翻页，上滑看日历，下滑回照片。默认带两张风景插画，可离线运行。

<p>
  <img src="doc/poster.png" width="30%" alt="相册的日景帆船插画">
  <img src="doc/calendar.png" width="30%" alt="日历布局，使用示例数据">
  <img src="doc/offline.png" width="30%" alt="未校时和缺少外设时的实际布局">
</p>

以上预览由固件的 C++ 渲染器输出。中图使用测试数据展示扩展接口，右图展示离线冷启动时的日历。实物整屏刷新时 BUSY 信号持续约 29 秒，照片、日历翻页都需要等待。

## 开始使用

1. 按[接线指南](doc/WIRING.md)连接 8 根线。实物为 ESP32-S3-N16R8 和鱼鹰光电 EPD037A02。仓库名沿用创建时的 A03。
2. 按[烧录指南](doc/FLASH.md)准备 PlatformIO。原生 USB 默认用 `album-usb`，板载 UART 转串口用 `album`，两种都提供外接 FT62xx 的环境。首次在空板写入固件和 LittleFS。日常更新固件只需上传程序。
3. 首次使用时在串口发 `?`，连接热点 `E-Album`，收藏包含 `#` 访问码的完整控制网址。热点地址固定为 `http://192.168.4.1/`，重启后沿用同一密码和书签。家庭 Wi-Fi 模式使用路由器分配的地址。详见[联网方式](doc/FLASH.md#联网方式)。也可以在电脑上直接打开 [tools/album.html](tools/album.html) 进行离线转换。

**触控条件**　实拍转接板的 8 针只引出显示接口。普通版使用手机触摸屏滑动，直接在墨水屏表面操作需要另配触摸层及控制器。串口也可以翻页。

## 图片与日历

- 手机上选择 JPG 或 PNG，用“原图”检查裁切和色彩。可切换“墨水屏模拟”或“六色像素”对照，切换预览不会改变发送文件。选择居中铺满或完整留白、六色抖动或纯色插画后，选 01 到 50 的编号发送。第二张请用新编号，写入同一编号会替换原图。转换在浏览器内完成。
- 已上传的照片可在“已存照片”中按编号选择，点**直接显示**即可跳过中间照片。左右连续翻页间隔小于 250 毫秒时会合并，只显示最后选中的一张。已经开始显色的整刷会先完成。导入第一张照片后内置插画自动隐藏。相册全屏显示照片，日历取当前照片中段作为横幅。
- 日历默认约每 **5 分钟**更新。手机网页展开“刷新设置”，选择间隔或“仅手动”，再点“保存设置”。手动模式下点“日历”更新一次。设备重启后保留选择。
- 实测整帧约 30 秒。固件在内存里合成照片、日期、时间和天气，画面有变化才发起一次整刷。整刷过程中屏幕仍会闪动。完成后至少留出 45 秒再自动刷新，照片页不会因校时或天气变化刷新。
- 首次用手机打开日历时，若设备尚未校时，会先用手机时间。配置 Wi-Fi 后可通过 NTP 自动校时。气温是指定地点的室外天气估计值，由 [Open-Meteo](https://open-meteo.com/en/docs) 提供，默认深圳。每 15 分钟请求一次，缓存超过 1 小时后在下一次绘制时隐藏。计划、电量、步数和空气质量留有接口，未接入时显示空值。

## 项目结构

沿用桌面鱼缸的 PlatformIO + Arduino 组织方式，分离状态、绘图、硬件和串口调试。通过按需刷新适应六色电子纸。

| 文件 | 职责 |
| --- | --- |
| [main.cpp](src/main.cpp) / [Album.h](src/Album.h) | 主循环、命令、翻页状态、手势与日历数据模型 |
| [User_Setup.h](src/User_Setup.h) / [LocalConfig.example.h](src/LocalConfig.example.h) | 引脚、触控方向、本地 Wi-Fi、地点与时区配置 |
| [Panel.cpp](src/Panel.cpp) / [Touch.cpp](src/Touch.cpp) | JD7601 复位、4 MHz SPI 分块传输、BUSY 等待、休眠与可选触控 |
| [Renderer.cpp](src/Renderer.cpp) / [Artwork.cpp](src/Artwork.cpp) | 六色绘图、中文点阵、日历卡片和内置插画 |
| [Photos.cpp](src/Photos.cpp) / [tools/album.html](tools/album.html) | LittleFS 图库、浏览器取色和滑动控制 |
| [Services.cpp](src/Services.cpp) / [Weather.cpp](src/Weather.cpp) | 热点和 Wi-Fi、设备网页、NTP、HTTPS 天气数据 |
| [test](test) | 桌面渲染、手势、模拟 SPI 及浏览器回归 |

开发细节见[图片格式与界面扩展](doc/ALBUM.md)。接线、首刷、串口指令和无硬件测试分别见[接线](doc/WIRING.md)与[烧录](doc/FLASH.md)。
