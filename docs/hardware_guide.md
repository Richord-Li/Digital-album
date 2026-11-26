# STM32 电子相册系统 

> **课题**：基于 STM32F103 的 BMP 图片显示、屏幕截图及串口控制电子相册
> **平台**：野火 F103 指南者（STM32F103VET6） + ILI9341 LCD（240×320） + XPT2046 触摸屏
> **开发环境**：Keil MDK uVision 5 + STM32 标准外设库 V3.5
> **上位机**：Python/Tkinter + pySerial（GB2312 编码通信）

---

## 目录

1. [项目概述](#1-项目概述)
2. [硬件平台与连接](#2-硬件平台与连接)
3. [系统架构](#3-系统架构)
4. [核心功能与实现原理](#4-核心功能与实现原理)
5. [关键技术难点与解决方案](#5-关键技术难点与解决方案)
6. [答辩 Q&A 预演](#6-答辩-qa-预演)
7. [演示流程建议](#7-演示流程建议)
8. [附录：代码文件索引](#8-附录代码文件索引)

---

## 1. 项目概述

### 1.1 项目目标

在野火 STM32F103 指南者开发板上实现一套完整的**电子相册系统**，具备以下能力：

- SD 卡 BMP 图片的浏览、全屏显示与特效处理
- 触摸屏 + 物理按键双模式人机交互
- PC 端串口全中文远程控制
- PC 上位机图形化操控
- 屏幕截图保存、幻灯片自动播放等扩展功能

### 1.2 功能清单

| 编号 | 功能 | 操作方式 |
|:---:|---|---|
| ① | SD 卡 BMP 文件浏览 | 按键 / 触摸 / 串口 |
| ② | 24 位 BMP 全屏显示（小图自动居中） | 按键 / 触摸 / 串口 |
| ③ | 5 种视觉特效（灰度/反色/马赛克/缩略图/原图） | 按键 / 串口 |
| ④ | 无极缩放（0.25x–4.0x）+ 四向平移 | 按键 / 串口 |
| ⑤ | 自动幻灯片播放（5 种过渡动画） | 按键 / 串口 |
| ⑥ | LCD 屏幕截图保存为 BMP 到 SD 卡 | 按键 / 串口 |
| ⑦ | 图片详细信息查询（分辨率/色深/日期） | 串口 |
| ⑧ | MIRROR 画面实时回传 PC | 串口 |
| ⑨ | PC 上位机图形化操控 | 上位机软件 |

### 1.3 技术指标

| 参数 | 指标 |
|---|---|
| MCU | STM32F103VET6, 72MHz, 64KB SRAM, 512KB Flash |
| LCD | ILI9341, 240×320, 16 位色（RGB565）, FSMC 8080 接口 |
| 触摸 | XPT2046 电阻式, SPI 接口 |
| 存储 | microSD 卡, FAT32 格式, SDIO 4 线模式 |
| 串口 | USART1, 115200bps, 8N1, GB2312 编码 |
| BMP 支持 | 24 位真彩色, 宽度 ≤ 320px |
| 文件管理 | 最多 64 个 BMP 文件, 8.3 短文件名 |
| 按键消抖 | 3 次确认, 800ms 长按阈值 |
| 触摸采样 | 300ms 防抖冷却 |

---

## 2. 硬件平台与连接

### 2.1 开发板资源

```
┌──────────────────────────────────────────┐
│           野火 STM32F103 指南者           │
│                                          │
│  ┌──────┐  ┌──────┐  ┌──────┐           │
│  │ KEY1 │  │ KEY2 │  │ LED  │           │
│  │ (PA0)│  │(PC13)│  │RGBx3 │           │
│  └──────┘  └──────┘  └──────┘           │
│                                          │
│  ┌──────────────────────┐                │
│  │    ILI9341 LCD       │                │
│  │    240×320 触摸屏     │                │
│  │    FSMC 8080 接口     │                │
│  │    XPT2046 触摸控制   │                │
│  └──────────────────────┘                │
│                                          │
│  ┌──────────┐  ┌──────────┐             │
│  │ microSD  │  │  USB-TTL │             │
│  │ (SDIO)   │  │ (USART1) │             │
│  └──────────┘  └──────────┘             │
└──────────────────────────────────────────┘
```

### 2.2 引脚分配

#### LCD — FSMC 8080 并行接口

| LCD 信号 | STM32 引脚 | FSMC 功能 | 说明 |
|---|---|---|---|
| CS | PD7 | FSMC_NE1 | 片选, Bank1 区域1 |
| DC | PD11 | FSMC_A16 | 命令/数据选择（地址线第16位） |
| WR | PD5 | FSMC_NWE | 写使能 |
| RD | PD4 | FSMC_NOE | 读使能 |
| RST | PE1 | GPIO | 硬件复位 |
| BK | PD12 | GPIO | 背光控制 |
| D0–D15 | PE7–PE15, PD8–PD10, PD14–PD15 | FSMC_D | 16 位数据总线 |

> **FSMC 原理**：STM32 的 FSMC 将 LCD 映射为外部 SRAM 地址空间。写地址 `0x6C000000` 时硬件自动产生"写命令"时序（DC=0），写地址 `0x6C000000 | (1<<16)` 时产生"写数据"时序（DC=1）。整个过程由硬件自动完成 8080 并行总线协议，16 位数据总线一次传输一个像素。

#### SD 卡 — SDIO 4 线模式

| SDIO 信号 | STM32 引脚 |
|---|---|
| SDIO_D0 | PC8 |
| SDIO_D1 | PC9 |
| SDIO_D2 | PC10 |
| SDIO_D3 | PC11 |
| SDIO_CK | PC12 |
| SDIO_CMD | PD2 |

#### 按键 & LED & 串口

| 外设 | 引脚 | 备注 |
|---|---|---|
| KEY1 | PA0 | 按下为高电平 |
| KEY2 | PC13 | 按下为高电平 |
| LED_R | PB5 | 低电平点亮 |
| LED_G | PB0 | 低电平点亮 |
| LED_B | PB1 | 低电平点亮 |
| USART1_TX | PA9 | 接 CH340 RX |
| USART1_RX | PA10 | 接 CH340 TX |

---

## 3. 系统架构

### 3.1 软件层次结构

```
┌─────────────────────────────────────────────┐
│             应用层 (User/album/)             │
│  album_core.c    — 状态机 + 模式分发         │
│  album_serial.c  — 串口命令解析与响应        │
│  album_browser.c — 文件浏览器 UI             │
│  album_effects.c — 特效滤镜管线              │
│  album_key.c     — 按键消抖 + 长短按检测     │
│  album_utils.c   — 工具函数                  │
├─────────────────────────────────────────────┤
│            中间件层                           │
│  FatFs R0.11a (ff.c)  — FAT32 文件系统       │
│  bmp/bsp_bmp.c        — BMP 解码器           │
│  font/fonts.c         — LCD 字库             │
├─────────────────────────────────────────────┤
│             驱动层 (User/)                    │
│  lcd/bsp_ili9341_lcd.c   — ILI9341 LCD 驱动  │
│  touch/bsp_xpt2046_lcd.c — XPT2046 触摸驱动  │
│  sdio/bsp_sdio_sdcard.c  — SDIO SD 卡驱动   │
│  Key/bsp_key.c           — 按键 GPIO 驱动    │
│  led/bsp_led.c           — LED GPIO 驱动     │
│  usart/bsp_usart.c       — USART 串口驱动    │
│  SysTick/bsp_SysTick.c   — 1ms 系统时钟      │
├─────────────────────────────────────────────┤
│           STM32 标准外设库 V3.5              │
│   CMSIS (core_cm3, system_stm32f10x)         │
│   FWlib (gpio/fsmc/sdio/usart/tim/...)      │
├─────────────────────────────────────────────┤
│              硬件层                           │
│   STM32F103VET6 + ILI9341 + XPT2046 + SD卡   │
└─────────────────────────────────────────────┘
```

### 3.2 主循环流程

```
main()
  ├── AlbumCore_Init()
  │     ├── SysTick_Config()     配置 1ms 系统时钟
  │     ├── ILI9341_Init()       初始化 LCD
  │     ├── USART_Config()       初始化串口 (115200-8N1)
  │     ├── LED_GPIO_Config()    初始化 LED
  │     ├── Key_GPIO_Config()    初始化按键 GPIO
  │     ├── XPT2046_Init()       初始化触摸屏
  │     ├── f_mount(&g_fs,"0:",1) 挂载 SD 卡 (FatFs)
  │     ├── Browser_Init()       扫描 SD 卡 BMP 文件
  │     └── Browser_Draw()       显示文件浏览界面
  │
  └── while(1) { AlbumCore_Run() }
              │
              ├── AlbumKey_Poll()             按键扫描 → 事件入队
              ├── AlbumKey_GetEvent()         取出事件 (非阻塞)
              ├── Handle_*(ev)                按当前模式分发处理
              ├── Slideshow_Tick()            幻灯片计时器检查
              ├── Serial_Poll()              串口命令轮询解析
              └── XPT2046_TouchEvenHandler()  触摸屏轮询
```

### 3.3 状态机设计

系统核心是一个**事件驱动的有限状态机**，共 6 种模式，由 `AlbumState g_album` 全局结构体维护状态。

```
                    ┌─────────────┐
                    │   BROWSER   │  ← 开机默认，显示 SD 卡文件列表
                    └──┬───┬───┬─┘
        KEY2短按/双击  │   │   └── KEY2长按 / 幻灯片 命令
        ┌─────────────┘   │        └──────────────┐
        ▼                 │                       ▼
  ┌──────────┐    KEY2长按              ┌────────────┐
  │  VIEWER  │←───────────────────────│ SLIDESHOW  │
  └─┬──┬──┘   返回浏览                 └────────────┘
    │  │
    │  └── KEY1长按 ──→ ZOOM_PAN       (缩放平移模式)
    │
    └── 特效 命令 ──→ EFFECT_SELECT    (特效选择模式)
```

| 模式 | 说明 | 进入方式 |
|---|---|---|
| BROWSER | 文件浏览，显示 BMP 列表 | 开机默认 / 从其他模式返回 |
| VIEWER | 全屏查看单张图片 | KEY2 短按 / 查看 命令 / 双击 |
| SLIDESHOW | 自动循环播放 | KEY2 长按 / 幻灯片 命令 |
| ZOOM_PAN | 缩放 + 四向平移 | KEY1 长按 / 缩放 命令 |
| EFFECT_SELECT | 5 种特效菜单选择 | 特效 命令 |
| INFO | 图片详细信息覆盖层 | 信息 命令 |

**全局状态结构体** `AlbumState`（`album_core.h`）：

```c
typedef struct {
    AlbumMode current_mode;        // 当前模式
    AlbumMode prev_mode;           // 上一个模式（用于返回）
    char current_file[256];        // 当前文件全路径
    int  file_index;               // 当前文件在浏览器中的索引
    int  file_count;               // 浏览器中文件总数
    float zoom;                    // 缩放比例 (0.25 ~ 4.0)
    int16_t pan_x, pan_y;          // 缩放平移偏移量
    uint8_t zoom_pan_dir;          // 平移方向 (0=→ 1=↓ 2=← 3=↑)
    uint8_t effect_id;             // 当前特效编号 (0~4)
    uint8_t slideshow_active;      // 幻灯片播放中标记
    uint16_t slideshow_interval_s; // 幻灯片间隔秒数
    uint8_t trans_id;              // 过渡动画编号 (0~5)
} AlbumState;
```

---

## 4. 核心功能与实现原理

### 4.1 BMP 图片解码与显示

**文件位置**：`User/bmp/bsp_bmp.c` → `LCD_Show_BMP()`

**BMP 文件格式**：

```
┌──────────────────────┐
│  文件头 (14 bytes)    │  bfType="BM"(0x4D42), bfSize, bfOffBits
├──────────────────────┤
│  信息头 (40 bytes)    │  biWidth, biHeight, biBitCount=24
├──────────────────────┤
│  像素数据             │  每像素 3 字节, 顺序为 B,G,R
│  (从下到上存储!)      │  每行补齐到 4 字节倍数
└──────────────────────┘
```

**解码流程**：

1. `f_open()` 打开文件 → 读取前 2 字节，验证 `0x4D42`（"BM"魔数）
2. 读取 BITMAPFILEHEADER：获取 `bfOffBits`（像素数据起始偏移）
3. 读取 BITMAPINFOHEADER：获取 `biWidth`、`biHeight`、`biBitCount`
4. 验证色深 ≥ 24 位
5. **关键处理**：BMP 像素从下到上存储，LCD 从上到下刷新，必须反向读取：

```c
for (i = 0; i < height; i++) {
    // BMP 第 (height-i-1) 行 → LCD 第 i 行
    f_lseek(&bmpfsrc, bfOffBits + (height - i - 1) * l_width);
    f_read(&bmpfsrc, pColorData, l_width, &read_num);

    for (j = 0; j < width; j++) {
        k = j * 3;
        red   = pColorData[k+2];   // BMP 存储顺序: B,G,R
        green = pColorData[k+1];
        blue  = pColorData[k];

        if (g_bmp_pixel_filter)    // ← 特效滤镜注入点
            g_bmp_pixel_filter(&red, &green, &blue);

        ILI9341_Write_Data(RGB24TORGB16(red, green, blue));
    }
}
```

6. **色彩转换**：RGB888（24位）→ RGB565（16位）

```
RGB888:  RRRRRRRR GGGGGGGG BBBBBBBB  (各通道 8 bit)
RGB565:  RRRRR GGGGGG BBBBB          (5+6+5 = 16 bit)

宏: #define RGB24TORGB16(R,G,B) ((R>>3)<<11 | (G>>2)<<5 | (B>>3))
```

**小图居中**：当图片小于 LCD 尺寸时，自动计算偏移使图片居中显示。

---

### 4.2 特效滤镜系统

**文件位置**：`User/album/album_effects.c`

**设计思想**：函数指针注入（策略模式）。通过全局变量 `g_bmp_pixel_filter` 在 `LCD_Show_BMP()` 的像素循环中逐像素回调，无需修改 BMP 解码核心代码即可添加任意滤镜。

```c
// 全局函数指针
BmpPixelFilter g_bmp_pixel_filter = NULL;

// 切换特效 = 更换函数指针
void Effect_Apply(uint8_t effect_id) {
    switch (effect_id) {
        case 0: g_bmp_pixel_filter = NULL;              break;  // 原图
        case 1: g_bmp_pixel_filter = Effect_Grayscale;  break;  // 灰度
        case 2: g_bmp_pixel_filter = Effect_Invert;     break;  // 反色
    }
}
```

| ID | 特效 | 算法 | 时间复杂度 |
|:--:|------|------|:---:|
| 0 | 原图 | 不做处理，直通 | O(1) |
| 1 | 灰度 | `Y = 0.299R + 0.587G + 0.114B` | O(1) |
| 2 | 反色 | `R=255-R, G=255-G, B=255-B` | O(1) |
| 3 | 马赛克 | 4×4 块像素求 RGB 均值，整块填充同色 | O(n²) |
| 4 | 缩略图 | 按比例间隔采样，2 倍缩小为原图 1/4 | O(n) |

> **为什么灰度公式中 G 的权重最大（0.587）？**
> 人眼视网膜中感知绿色的视锥细胞约占 60%，对绿色亮度最敏感。BT.601 标准基于此生物学事实制定亮度公式。

---

### 4.3 缩放与平移

**文件位置**：
- `User/bmp/bsp_bmp.c` → `LCD_Show_BMP_Zoom()` — 缩放渲染引擎
- `User/album/album_core.c` → `Handle_ZoomPan()` — 缩放模式的按键处理

**算法**：最近邻插值（Nearest-Neighbor）。

```
对 LCD 每个像素 (out_x, out_y)：
  src_x = pan_x + out_x / zoom    → 四舍五入取整
  src_y = pan_y + out_y / zoom    → 四舍五入取整
  取 BMP[src_x][src_y] 像素色 → 写入 LCD[out_x][out_y]
```

**行缓存优化**：用 `last_bmp_row` 变量记录上一次读取的 BMP 行号，同一行不重复读 SD 卡：

```c
if (bmp_row != last_bmp_row) {
    f_lseek(&bmpfsrc, bfOffBits + bmp_row * l_width);
    f_read(&bmpfsrc, pColorData, l_width, &read_num);
    last_bmp_row = bmp_row;
}
```

**缩放锚点**：切换缩放比例时保持屏幕中心点不变：

```c
center_sx = pan_x + 120.0 / old_zoom;    // 旧缩放下的中心 BMP 坐标
center_sy = pan_y + 160.0 / old_zoom;
pan_x = center_sx - 120.0 / new_zoom;    // 新缩放下保持同一点居中
pan_y = center_sy - 160.0 / new_zoom;
```

**平移步长自适应**：`pan_step = 20 / zoom`，放大时小步精调，缩小时大步快移。

---

### 4.4 幻灯片 + 过渡动画

**文件位置**：`User/album/album_core.c` → `Slideshow_Tick()` + `slideshow_do_transition()`

**定时器驱动**（非阻塞方式）：

```c
void Slideshow_Tick(void) {
    uint32_t now = AlbumKey_GetTicks();  // 毫秒级系统 tick
    if (now - g_slideshow_last_tick >= g_album.slideshow_interval_s * 1000) {
        g_slideshow_last_tick = now;
        core_slideshow_advance();  // 播放过渡动画 → 加载下一张
    }
}
```

**5 种过渡动画**：

| 动画 | 原理 | 参数 |
|---|---|---|
| wipe_right | 逐列清黑，从左向右推进 | 20 步，每步 12px |
| wipe_left | 逐列清黑，从右向左推进 | 20 步，每步 12px |
| wipe_up | 逐行清黑，从下向上推进 | 20 步，每步 16px |
| wipe_down | 逐行清黑，从上向下推进 | 20 步，每步 16px |
| fade（百叶窗） | 先隔 32 行清 8 行 → 隔 16 行 → 隔 8 行 → 全清 | 3 轮，渐密 |

动画速度由软件延时循环控制（约 80K 次空循环/步）。

---

### 4.5 屏幕截图

**文件位置**：`User/bmp/bsp_bmp.c` → `Screen_Shot()`

**原理**：反向操作——从 LCD GRAM 逐像素读取，按 BMP 格式写入 SD 卡。

```
流程：

1. 手动构造 54 字节 BMP 文件头:
   - 前 2 字节: "BM" 标识
   - 第 2–5 字节: 文件大小 = W×H×3 + H×(W%4) + 54
   - 第 18–21 字节: 图像宽度
   - 第 22–25 字节: 图像高度
   - 第 28–29 字节: 色深 = 24

2. f_open(CREATE_ALWAYS) → 写入文件头

3. 逐像素:
   ILI9341_GetPointPixel(x, y) → RGB565
     → 分离为 R, G, B
     → 按 B, G, R 顺序写入文件（BMP 格式要求）
     → 每行末尾补齐到 4 字节对齐

4. f_close()
```

**LED 状态反馈**：蓝色（截图中）→ 绿色（成功）/ 红色（失败）。

---

### 4.6 按键消抖与长短按检测

**文件位置**：`User/album/album_key.c` → `AlbumKey_Poll()`

**三态状态机**：

```
        按下              连续 3 次读到高电平
 IDLE ────→ DEBOUNCE ────────────────→ PRESSED
  ↑          │ 读到低 → 回 IDLE         │
  │          └─────────────────────────┘
  │                                      │
  └── 释放且 < 800ms → KEY_SHORT ────────┘
  └── 按住 ≥ 800ms  → KEY_LONG (仅触发一次)
```

**关键参数**：
- 消抖确认：连续 3 次读到高电平（约 30ms）
- 长短按分界：800ms
- 长按防重入：`g_k1_long_fired` 标记，触发一次后不再重复
- 事件队列：环形缓冲（深度 8），非阻塞 FIFO 存取

---

### 4.7 触摸手势识别

**文件位置**：`User/album/album_core.c` → `XPT2046_TouchUp/Down()` + `touch_dispatch_*()`

**手势判定逻辑**：

```
TouchDown → 记录起始坐标 (start_x, start_y)
TouchUp   → 计算位移: dx = x - start_x, dy = y - start_y

if |dx| > 阈值 && |dx| > |dy|:
    dx < 0 → 左滑（下一页 / 下一张）
    dx > 0 → 右滑（上一页 / 上一张）

elif |dy| > 阈值 && |dy| > |dx|:
    垂直滑动（预留）

else:
    点击 → 按当前模式分发（打开文件 / 暂停幻灯片 / 返回浏览等）
```

**300ms 冷却期**（`TOUCH_COOLDOWN_MS`）：防止触摸释放时的抖动导致重复触发同一手势。

---

### 4.8 串口通信协议

**文件位置**：`User/album/album_serial.c` → `Serial_Poll()`

**物理层**：USART1, 115200bps, 8 数据位, 1 停止位, 无校验

**数据链路层**：

- 采用**轮询模式**接收（非中断），避免与 FatFs 文件操作冲突
- 逐字符读取到环形缓冲区
- `\r` 或 `\n` 立即触发解析
- 200ms 无新字符自动超时提交

**应用层协议**（全中文，GB2312 编码）：`命令 [空格 参数] \r\n`

```
请求示例:
  帮助\r\n
  特效 灰度\r\n
  查看 pic1.bmp\r\n

响应格式:
  成功: OK {"key":"value", ...}     ← JSON 格式（键名保留英文）
  失败: 错误 描述
```

**全部串口命令**：

| 类别 | 命令 | 功能 |
|---|---|---|
| 文件 | `列表 [页]` | 列出 SD 卡 BMP 文件（JSON，每页 8 个） |
| | `查看 文件名` | 打开指定图片进入查看模式 |
| | `删除 文件名` | 删除 SD 卡上的文件 |
| 浏览 | `下一张` / `上一张` | 切换上/下一张图片 |
| | `信息 [文件]` | 查询分辨率/色深/大小/修改日期（JSON） |
| 特效 | `特效 原图/灰度/反色/马赛克/缩略图` | 设置 5 种特效 |
| 视图 | `缩放 0.25~4.0` | 缩放并进入缩放平移模式 |
| | `镜像 [1-4]` | LCD 画面二进制回传 PC |
| 幻灯片 | `幻灯片 开 [秒]` / `幻灯片 关` | 启动/停止自动播放 |
| | `过渡 原图/右擦/左擦/上擦/下擦/百叶窗` | 设置过渡动画类型 |
| 工具 | `截屏 文件名` | 截取当前屏幕保存为 BMP |
| 系统 | `状态` / `帮助` / `时间` | 状态查询 / 命令列表 / 设置时间 |

**MIRROR 二进制帧格式**：

```
┌──────┬──────┬───────────────┬────────────────┬──────┬──────┐
│ 0xAA │ 0x55 │ 4字节长度(大端) │ RGB565 原始像素  │ 0x55 │ 0xAA │
│ 帧头  │      │ = 像素总数×2   │   pixel data    │       │  帧尾 │
└──────┴──────┴───────────────┴────────────────┴──────┴──────┘
```

MIRROR 回传支持 1/2/3/4 倍下采样，全分辨率（240×320）约需 13 秒 @ 115200bps。

---

### 4.9 文件浏览器

**文件位置**：`User/album/album_browser.c`

**数据结构**：

```c
typedef struct {
    char name[64];      // 文件名
    uint32_t size;      // 文件大小（字节）
} FileEntry;

typedef struct {
    FileEntry files[64];   // 最多 64 个 BMP 文件
    uint8_t   count;        // 实际文件数量
    uint8_t   cursor;       // 当前选中索引
    uint8_t   page;         // 当前页码
    uint8_t   dirty;        // 脏标记（需重绘）
} BrowserState;
```

**扫描流程**：

```
f_opendir("0:")          打开 SD 卡根目录
  ↓ (循环)
f_readdir()               读取目录项
  ↓
is_bmp_file()             过滤 .bmp 后缀（不区分大小写）
  ↓
存入 files[]              计数器递增
  ↓
f_closedir()
```

**列表 UI**：每页 10 行，每行 18px 高。选中项绿底黑字高亮。`dirty` 标记机制避免无意义的屏幕重绘。

---

## 5. 关键技术难点与解决方案

### 难点 1：BMP 的行序颠倒

**问题**：BMP 格式规定像素数据从**左下角**开始、向上逐行存储（Bottom-Up）；而 ILI9341 LCD 从**左上角**开始、向下刷新。直接按文件顺序读取会导致图片上下翻转。

**解决**：反向寻行——读取 BMP 文件时，第 `height-i-1` 行对应 LCD 的第 `i` 行。

```c
f_lseek(&bmpfsrc, bfOffBits + (height - i - 1) * l_width);
```

---

### 难点 2：BMP 的 BGR 色彩顺序

**问题**：BMP 24 位色存储顺序是 **B, G, R**（蓝、绿、红），而通常习惯和 LCD 期望的顺序是 R, G, B。

**解决**：在像素循环中显式交换通道：

```c
red   = pColorData[k+2];  // BMP 第 3 字节才是红色
green = pColorData[k+1];
blue  = pColorData[k];    // BMP 第 1 字节是蓝色
```

---

### 难点 3：长文件名导致 FatFs 卡死

**问题**：FatFs 启用长文件名（`_USE_LFN=1`）后，`f_readdir()` 在遍历包含中文文件名的目录时会卡死在 `ff.c` 内部。

**原因**：中文编码转换需要 `cc936.c` 中的巨型 Unicode 转换表（约 728KB），超出 STM32F103 的 64KB SRAM 容量，导致内存越界或栈溢出。

**解决**：在 `ffconf.h` 中设置 `_USE_LFN=0`，仅使用 8.3 短文件名。Windows 在格式化后会为长文件名自动生成短文件名别名（如 `PHOTO~1.BMP`），可正常识别。

---

### 难点 4：FSMC 与 SDIO 总线共存

**问题**：FSMC（LCD）和 SDIO（SD 卡）在 STM32 内部使用独立的总线控制器，但在 FatFs 文件读写期间若发生中断嵌套，可能引发总线仲裁冲突。

**解决**：
- 串口接收采用**轮询模式**（`Serial_Poll()` 在主循环中调用），而非中断模式
- `f_lseek` + `f_read` 在循环内连续执行，避免中途被中断打断
- SysTick 中断仅做毫秒计数，不执行复杂操作

---

### 难点 5：MCU 内存有限（64KB SRAM）

**问题**：一张全屏 BMP 图片（240 × 320 × 3 ≈ 230KB）远超 STM32F103 的 64KB SRAM，无法一次性读入内存。

**解决**：
- 行缓冲 `pColorData[960]` 仅缓存**一行**像素数据（320 像素 × 3 字节/像素）
- 边读边写：从 SD 卡读一行 → 立即转换为 RGB565 → 写入 LCD GRAM
- 以时间换空间，不缓存完整图像

---

### 难点 6：串口命令中文化及编码一致性

**问题**：将串口命令从英文改为中文后，Keil ARMCC V5 编译器不识别 UTF-8 编码的中文字符串，导致编译失败（引号被"吞掉"）。

**原因**：ARMCC V5 仅支持 GB2312/ANSI 编码的源文件。UTF-8 中文每字 3 字节被编译器错当 GB2312（2 字节/字）解析。

**解决**：
- 固件端：`album_serial.c` 和 `album_core.c` 均以 **GB2312** 编码保存
- 上位机端：`photo_album_host.py` 发送时使用 `.encode('gb2312')`
- 两端编码一致，`strcmp()` 逐字节比较正确匹配

---

## 6. 答辩 Q&A 预演

### 6.1 高频问题

**Q1：BMP 文件格式是怎样的？解析流程是什么？**

> - 文件头 14B + 信息头 40B + 像素数据
> - 前 2 字节为 "BM" 魔数（0x4D42），用于格式验证
> - 像素存储：Bottom-Up（从下到上），BGR 顺序（蓝绿红）
> - 代码用 `height - i - 1` 反向读行，`k+2` 取红色通道
> - 每行字节数必须是 4 的倍数，不足补齐

**Q2：FatFs 文件系统在你的项目中扮演什么角色？**

> - 挂载：`f_mount(&g_fs, "0:", 1)` 挂载 SD 卡
> - 遍历：`f_opendir()` + `f_readdir()` 列出文件
> - 读取：`f_open()` + `f_lseek()` + `f_read()` 按行读 BMP
> - 写入：`f_write()` 写入截图文件
> - 配置在 `ffconf.h`，底层磁盘 I/O 适配在 `diskio.c`

**Q3：特效是怎么实现的？灰度公式为什么 G 的系数最高？**

> - 方法：全局函数指针 `g_bmp_pixel_filter` 在像素循环中回调
> - 灰度：`Y = 0.299R + 0.587G + 0.114B`（BT.601 标准）
> - G 系数最高是因为人眼视锥细胞约 60% 感知绿色，对绿色亮度最敏感
> - 反色：各通道取反 `255 - 原值`
> - 马赛克：块平均 + 整块填充；缩略图：比例降采样

**Q4：按键消抖怎么做的？长短按如何区分？**

> - 三态状态机：IDLE → 消抖（连续 3 次读到高）→ 按下
> - 释放时判断：按住时长 < 800ms = 短按，≥ 800ms = 长按
> - 长按只触发一次：`g_k1_long_fired` 标记防止重复

**Q5：FSMC 是怎么驱动 ILI9341 LCD 的？**

> - FSMC 将 LCD 映射到外部 SRAM 地址空间
> - 写 0x6C000000 → LCD 命令寄存器
> - 写 0x6C000000 | (1<<16) → LCD 数据寄存器
> - 硬件自动生成 8080 总线时序，16 位数据总线一次传一个像素

**Q6：串口命令为什么用中文？编码问题怎么解决的？**

> - 串口命令全部中文化（如"列表""特效 灰度""幻灯片 关"），PC 端和固件端统一使用 **GB2312** 编码
> - 固件源文件保存为 GB2312（Keil ARMCC V5 原生支持）
> - PC 上位机 `.encode('gb2312')` 发送
> - `strcmp()` 逐字节比较，只要两端编码一致就能正确匹配

---

### 6.2 进阶问题

**Q7：为什么不支持长文件名和中文文件名？**

> - `_USE_LFN=1` 需加载 cc936.c 编码表（728KB），超出 STM32F103 的 64KB SRAM
> - 遍历目录时会因内存越界/栈溢出卡死
> - 改用 `_USE_LFN=0`，使用 8.3 短文件名

**Q8：如果让你继续改进这个项目，你会做哪些方向？**

> - **JPEG 解码**：用 TJpgDec 等轻量库支持压缩格式，节省 SD 存储空间
> - **DMA 加速**：像素数据用 DMA 批量写入 LCD，释放 CPU
> - **双缓冲**：一行显示时后台预读下一行，消除读取等待
> - **更高波特率**：MIRROR 回传用 460800bps+，大幅缩短画面传输时间
> - **LCD 中文界面**：添加中文字库（约 60 个汉字，2KB ROM），界面文本全部中文化

---

## 7. 演示流程建议

### 7.1 设备准备清单

- [ ] 野火 STM32F103 指南者开发板（已烧录固件）
- [ ] ILI9341 LCD 触摸屏（已正确连接）
- [ ] microSD 卡（FAT32 格式，已放入测试 BMP 图片）
- [ ] USB-TTL 串口模块（CH340，已连接 PA9/PA10/GND）
- [ ] PC 端打开上位机 `photo_album_host.py`（GB2312 编码）或串口助手

### 7.2 推荐演示顺序（6–8 分钟）

```
步骤 1: 上电 → 显示欢迎画面 → 自动进入文件浏览器
        讲解: "SD 卡挂载成功后，FatFs 遍历根目录，过滤 .bmp 文件"
        串口输出: ========= 电子相册系统 =========
                  SD卡挂载成功

步骤 2: 按键浏览 + 打开图片
        按 KEY2 短按 → 全屏显示 BMP 图片
        讲解: "BMP 解码流程：验证文件头 → 反向逐行读取 → RGB888 转 RGB565"

步骤 3: 特效演示
        上位机点击"灰度"按钮 → 图片变黑白
        上位机点击"反色"按钮 → 图片反色
        讲解: "函数指针注入模式，无需修改解码核心代码即可扩展新滤镜"

步骤 4: 缩放演示
        上位机点击 x2.0 → 2 倍放大
        按键平移浏览图片细节
        讲解: "最近邻插值算法 + 行缓存优化 + 中心锚点缩放"

步骤 5: 幻灯片播放
        长按 KEY2 → 启动自动幻灯片
        展示过渡动画效果
        讲解: "非阻塞定时器驱动，5 种软件过渡动画"

步骤 6: 截图演示
        上位机点击"截图"按钮
        LED 蓝→绿 表示截图成功
        讲解: "从 LCD GRAM 逐像素读取，构造 BMP 文件头写入 SD 卡"

步骤 7: 全中文串口交互展示（加分项）
        手动输入: 帮助
        回复:     命令: 状态 列表 下一张 上一张 查看 信息 特效...
        手动输入: 状态
        回复:     OK {"mode":"viewer","file":"0:pic1.bmp",...}
```

### 7.3 应急预案

| 意外情况 | 应对 |
|---|---|
| LCD 白屏 / 花屏 | 重新上电复位，检查 FSMC 排线 |
| SD 卡不识别 | 更换 FAT32 格式卡，确认卡槽接触 |
| 串口无响应 | 检查 TX/RX 交叉、波特率 115200、COM 口号、编码是否 GB2312 |
| 某张图片无法显示 | 用画图软件重新"另存为 → 24位位图(.bmp)" |

---

## 8. 附录：代码文件索引

| 文件 | 核心内容 |
|---|---|
| `User/main.c` | 程序入口（12行）：Init → 主循环 |
| `User/album/album_core.c` | **核心**：6 种模式状态机 + Handle_* 函数（1001行） |
| `User/album/album_core.h` | AlbumState 结构体 + AlbumMode 枚举 |
| `User/album/album_serial.c` | **串口协议**：全中文命令解析、响应、MIRROR 回传（529行） |
| `User/album/album_browser.c` | 文件浏览器：FatFs 遍历 + 列表 UI 渲染（263行） |
| `User/album/album_effects.c` | 5 种特效 + 马赛克/缩略图独立渲染函数（182行） |
| `User/album/album_key.c` | 按键消抖状态机 + 长短按事件生成（165行） |
| `User/album/album_utils.c` | BMP 后缀检测 + 文件名日期解析（69行） |
| `User/bmp/bsp_bmp.c` | BMP 解码器：显示/缩放显示/截图三大函数（390行） |
| `User/lcd/bsp_ili9341_lcd.c` | ILI9341 驱动（FSMC 8080 接口） |
| `User/touch/bsp_xpt2046_lcd.c` | XPT2046 触摸控制器驱动 |
| `User/sdio/bsp_sdio_sdcard.c` | SDIO SD 卡底层驱动 |
| `User/FATFS/ff.c` | FatFs R0.11a 文件系统核心 |
| `User/FATFS/ffconf.h` | FatFs 配置（`_USE_LFN=0`） |
| `野火串口调试助手/.../photo_album_host.py` | **PC 上位机**：Tkinter GUI + GB2312 通信 |

---

