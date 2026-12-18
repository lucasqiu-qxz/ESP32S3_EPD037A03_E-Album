# 图片格式与界面扩展

## 两种导入方式

| 场景 | 做法 |
| --- | --- |
| 手机单张传图 | 设备启动后发 `?`，用手机浏览器打开完整链接，在预览区选图、选择编号并发送。重启后链接和热点密码会变化 |
| 电脑离线备图 | 双击本机的 `tools/album.html`，选图后下载 `.e6` 文件，命名为 `01.e6` 到 `50.e6`，放进根目录的 `data/`，首次使用 `uploadfs` 整体写入 |

公开仓库中的 HTML 源码需要下载到本机打开。本地页面不显示手机控制按钮。网页画布展示待上传的照片，滑动指令控制设备端，网页没有读取设备上已存照片的接口。上传时只发送转换后的像素字节。请仅在自己的可信局域网使用，控制和上传走明文 HTTP。

每个文件固定 172800 字节，按 480 像素宽、720 行排列，左上为起点。无文件头，无行填充。每字节左像素占高四位，右像素占低四位，一行 240 字节。黑、白、黄、红、蓝、绿依次编码为 `0、1、2、3、5、6`。例如 `01 23 56` 代表顺序排列的六个像素。纯色插画按距离选择最近色，照片模式采用 Floyd–Steinberg 误差扩散。面板颜料、环境光和预览 RGB 数值存在差异。

**文件格式与 SPI 传输顺序不同。** [Panel.cpp](../src/Panel.cpp) 每次将 8 列重排到 2880 字节的缓冲区。JD7601 竖幅模式从左下角开始，逐列向上扫描，共 480 列，每列 360 字节。首字节的高、低四位分别是 (0,719) 和 (0,718)。不要提前旋转或重排上传的文件。若跳过转换，画面会横向重复并出现错行。列顺序参考[同型号的驱动说明](https://lingflux.com/en/experiments/esp32/esp32-epd037a02-jd7601-hello-agenda-photo/)，由[模拟 SPI 测试](../test/panel.cpp)按像素回读核对。

手机上传校验访问码、编号、大小和色码。通过后写入临时文件再改名。启动扫描时过滤错误尺寸，读取时检查色码。损坏的文件回退到内置插画，并输出编号。照片留在 LittleFS，重启从最小编号开始。暂未提供逐张删除功能。

## 日历接口

日历界面使用 [Album.h](../src/Album.h) 中的 `Calendar`，由 [Weather.cpp](../src/Weather.cpp) 中的 `currentCalendar()` 组装，在 [Renderer.cpp](../src/Renderer.cpp) 中绘制。新增数据源时先在后台刷新缓存，渲染时读取快照。

| 字段 | 使用方式 |
| --- | --- |
| `year/month/day/weekday/hour/minute` | 本地时间，周日为 0，年份为 0 时显示待同步 |
| `city` / `weather` | 地点、气温、天气码和最近成功时间。天气来源为 [Open-Meteo](https://open-meteo.com/)，数据按 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 署名使用，气温取整并把天气码归类显示 |
| `agenda[0..1]` | 两行短文本，适合每行 9 个以内汉字。字符串必须在渲染结束前一直有效 |
| `battery` / `steps` | 电量为 0 至 100 的整数，步数为非负整数，默认 -1 |
| `air` | 空气质量短文本，默认空指针 |

实际硬件没有提供参考图套件的电池管理或计步数据。测试文件 [host.cpp](../test/host.cpp) 演示如何接入所有字段。自定义源有变化时，在主循环日历页设置 `app.dirty = true`。不要在网络任务直接写渲染缓存。横幅使用当前照片的 x=14…465、y=178…401 区域，制作照片时可将主体放在此区域。

## 字库与署名

固件自带 [Glyphs.inc](../src/Glyphs.inc)，含固定界面文本、常用城市、英文和数字。超出字库的字显示方框。新增中文时，在 [font.py](../tools/font.py) 的 `LABELS` 中加入需要的字，下载 [Noto Sans CJK SC Bold](https://github.com/notofonts/noto-cjk/blob/main/Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Bold.otf)，安装 Pillow，再在根目录运行以下命令。

```powershell
python tools/font.py "字体所在目录\NotoSansCJKsc-Bold.otf"
```

字形来源为 Adobe 的 Noto Sans CJK SC Bold，预先转换为 1 位点阵，保留 [SIL OFL 1.1 许可](OFL.txt)。显示命令的厂家来源和适配说明见[接线依据](WIRING.md)。天气服务的 TLS 信任根取自 [ISRG Root X1 / X2](https://letsencrypt.org/certificates/)。若服务商更换证书链，请重新验证并按需更新 [WeatherRoots.h](../src/WeatherRoots.h)。
