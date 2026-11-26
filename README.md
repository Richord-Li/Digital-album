# Digital Album — STM32F103 电子相册系统 & STM32 Album Studio

基于 **野火 STM32F103 指南者（STM32F103VET6）** 的全功能嵌入式电子相册系统，包含 **Keil MDK 固件工程** 与全新重构的 **Apple Liquid Glass 风格 Web 控制台 + 串口协议后端调试台（STM32 Album Studio v4.1）**。

---

## 界面预览

### 1. 相册控制台（STM32 Album Studio）
> 支持离线仿真演示 / 实体串口切换、SD 卡文件管理、24 位 BMP 一键转换、5 种实时特效、0.25×~4.0× 缩放平移、幻灯片过渡动画、8 色涂鸦工作台与 LCD 画面镜像。

![STM32 Album Studio 相册控制台](docs/preview_album_studio.png)

### 2. 串口后端与协议调试台（`/serial`）
> 支持 GB2312 文本 / HEX 报文 / 双栏对照实时流、TX/RX 字节统计、自定义终止符与定时循环压测、以及 `AA 55 ... 55 AA` MIRROR 大端 RGB565 二进制帧实时解析诊断。

![STM32 Album Studio 串口后端调试台](docs/preview_serial_backend.png)

---

## 核心特性

### 下位机固件（`firmware/`）
- **硬件平台**：STM32F103VET6（72MHz / 64KB SRAM / 512KB Flash）+ ILI9341 240×320 RGB565 LCD（FSMC 8080 16 位并口）+ XPT2046 电阻触摸屏 + SDIO 4 线 microSD 卡 + KEY1/KEY2 + RGB LED + USART1。
- **BMP 解码与截图**：支持 24 位真彩色 BMP 单行流式解码（反向行序 + BGR 转 RGB565，960B 行缓冲适配 64KB SRAM）；支持从 LCD GRAM 读回像素生成标准 24 位 BMP 截图保存至 SD 卡。
- **8 模式事件驱动状态机**：文件浏览（`BROWSER`）、全屏查看（`VIEWER`）、自动幻灯片（`SLIDESHOW`，5 种过渡动画）、缩放平移（`ZOOM_PAN`，最近邻插值 + 行缓存优化）、视觉特效（`EFFECT_SELECT`，原图/灰度/反色/马赛克/缩略图）、触摸涂鸦（`GRAFFITI`）、图片信息（`INFO`）与菜单（`MENU`）。
- **全中文 GB2312 串口协议**：115200-8N1 轮询接收，支持 JSON 状态响应、`时间` FatFs 校时、`涂鸦/画笔/移动` 遥控及 `镜像 [1-4]` 二进制画面回传。

### 上位机控制台（`studio/`）
- **零 Web 框架依赖**：仅需 Python 标准库 + `pyserial` + `Pillow`，运行即开即用。
- **修复 RGB565 镜像字节序**：固件采用大端发送像素，后端统一使用 `>H` 正确解码并输出 PNG 预览。
- **24 位 BMP 一键转换器**：拖拽任意 JPG/PNG/WebP 自动裁切适配 240×320 标准 24 位 BMP 与 FatFs 8.3 短文件名。
- **内置离线仿真模式**：无开发板时可直接打开页面演示全部交互流程与滤镜效果。

---

## 目录结构

```text
Digital-album/
├── firmware/                  # STM32F103 Keil MDK 固件工程
│   ├── Libraries/             # CMSIS 与 STM32 标准外设库 V3.5
│   ├── Project/RVMDK（uv5）/   # Keil uVision 5 工程文件 (BH-F103.uvprojx)
│   └── User/                  # 应用层 (album/)、BMP 解码、FatFs、LCD/触摸/SDIO 驱动
├── studio/                    # STM32 Album Studio v4.1 上位机
│   ├── album_studio_server.py # 本地 HTTP + 串口桥接后端服务
│   ├── index.html             # 相册控制台页面 (/)
│   ├── serial_console.html    # 串口后端与协议调试台 (/serial)
│   └── requirements.txt       # Python 依赖清单
├── assets/
│   └── sd_samples/            # 5 张测试用 24 位 BMP 图片（可直接拷入 FAT32 SD 卡根目录）
└── docs/
    ├── hardware_guide.md      # 硬件引脚分配、技术原理与答辩指南
    ├── preview_album_studio.png
    └── preview_serial_backend.png
```

---

## 快速开始

### 1. 启动上位机控制台
```bash
pip install -r studio/requirements.txt
python studio/album_studio_server.py
```
启动后浏览器将自动打开：
- **相册工作台**：`http://127.0.0.1:8765/`
- **串口后端台**：`http://127.0.0.1:8765/serial`

> 提示：若暂未连接 STM32 开发板，也可以直接双击打开 `studio/index.html` 体验内置的离线仿真演示模式。

### 2. 烧录 STM32 固件
1. 使用 **Keil MDK uVision 5** 打开 `firmware/Project/RVMDK（uv5）/BH-F103.uvprojx`。
2. 编译并下载固件至野火 STM32F103 指南者开发板。
3. 将 `assets/sd_samples/` 中的 `.bmp` 文件拷贝至 FAT32 格式 microSD 卡根目录并插入开发板。
4. 通过 USB-TTL（CH340）连接 USART1（PA9/PA10，115200-8N1），在控制台选择对应 COM 口连接即可。

---

## 详细技术文档
更多硬件引脚表、FSMC/SDIO/FatFs 设计细节与答辩 Q&A 请查阅 [docs/hardware_guide.md](docs/hardware_guide.md)。
