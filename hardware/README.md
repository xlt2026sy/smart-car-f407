# 硬件资料

| 目录 / 文件 | 说明 |
| --- | --- |
| `schematic/smart-car-schematic.pdf` | 整车板级原理图（A3，1 页）：核心板排针、TB6612 电机驱动、循迹比较器、超声波、蓝牙、电源、OLED 等 |
| `schematic/smart-car-schematic.png` | 同上，2275×1612 预览图，方便直接查看 |
| `schematic/core-board-schematic.pdf` | 立创·天空星 STM32F407VET6 核心板原理图（9 页） |
| `schematic/core-board-schematic-p1.png` | 核心板原理图首页预览 |
| `datasheets/DS18B20-datasheet-zh.pdf` | DS18B20 数据手册（中文对照版） |
| `datasheets/DS18B20-annotated.pdf` | DS18B20 时序标注版，配合 `app/one_wire.c` 阅读 |

## 说明

- 固件实际使用的引脚以 [`app/board.h`](../app/board.h) 和各模块 `*_init()` 为准。
- 原理图中的网络标号对应参考设计，实物接线以代码为准。
- 板级连接速查见根目录 [README](../README.md) 的「3.1 引脚分配」。
