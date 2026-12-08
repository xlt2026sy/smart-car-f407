# 智能小车 · STM32F407 + FreeRTOS

> 一台农业巡检小车：15 ms 控制环完成白线循迹与扫描式避障，经过十字路口自动停车，舵机压入土壤测湿度、ESP32-CAM 拍照识别病害，结果经蓝牙上报；低优先级任务负责自动滴灌和 OLED 显示。

*An agricultural inspection robot car on STM32F407VET6: a 15 ms control loop for line following and scan-based obstacle avoidance, automatic stop-and-inspect at crossroads (soil moisture + ESP32-CAM disease classification), Bluetooth telemetry, drip irrigation state machine and an SSD1306 dashboard — all scheduled by FreeRTOS.*

---

## 1. 项目简介

这是一个从零搭建的嵌入式综合项目，目标是把「实时控制 + 多传感器 + 外设驱动 + 通信协议 + 上位机交互」放进同一套 FreeRTOS 固件里，并且让**每一条时间约束都能在代码里找到依据**。

| 能力 | 实现方式 |
| --- | --- |
| 白线循迹 | 3 路红外（LM393）+ 比例（P）控制，单轮速度限幅 |
| 避障 | HC-SR04 超声波，旋转车身扫描 5 个方向，选最远方向绕行 |
| 十字路口识别 | 三路全黑连续去抖 3 轮确认，跨轮状态机，不阻塞控制环 |
| 巡检作业 | 路口停车 → 舵机压土壤探头 → 拍照识别 → 存记录 → 蓝牙上报 |
| 自动滴灌 | 土壤湿度阈值 + 雨滴抑制 + 泵时长/冷却/每日次数限制的状态机 |
| 蓝牙遥控 | HC-05 行协议：前进/后退/转向/急停/拍照/查询 |
| 状态显示 | SSD1306 128×64 OLED，两页每 5 s 轮播电压/温度/土壤湿度、雨况/病害结果 |
| 调试链路 | USART1 分级日志（每模块独立 TAG），115200 8N1 |

## 2. 系统概览

### 2.1 数据流

```mermaid
flowchart LR
    IR["3 路红外循迹"] --> NAV["task_nav 15 ms 控制环"]
    US["HC-SR04 超声波"] --> NAV
    NAV --> MOTOR["电机 PWM TIM4 CH3/CH4 20 kHz"]
    NAV -->|"队列 g_q_inspect"| INSP["task_inspect 巡检作业"]
    INSP --> SERVO["舵机 TIM3 CH4 50 Hz"]
    INSP --> SOIL["土壤湿度 ADC1_IN0"]
    INSP --> CAM["ESP32-CAM USART2 行协议"]
    INSP --> REC["巡检记录 16 条 + 互斥锁"]
    INSP --> BLE["蓝牙 HC-05 USART3"]
    SEN["task_bt_sensor 1 s"] --> BLE
    BLE --> BTC["task_bt_cmd 事件驱动"]
    BTC -->|"运动命令"| MOTOR
    BTC -->|"SHOT 投递"| INSP
    HK["task_housekeeping 1 s"] --> IRR["滴灌状态机"]
    IRR --> PUMP["水泵继电器 PE2"]
    RAIN["雨滴 ADC1_IN1"] --> IRR
    HK --> OLED["OLED I2C1"]
    HK --> BLE
```

### 2.2 任务划分

| 任务 | 优先级 | 栈（word） | 触发 | 职责 |
| --- | --- | --- | --- | --- |
| `task_nav` | 5 | 512 | 15 ms 周期 | 循迹、避障、十字判定、巡检点停车 |
| `task_bt_cmd` | 3 | 512 | 串口整行到达 | 解析蓝牙命令、回 ACK、把重活投递出去 |
| `task_inspect` | 2 | 1024 | 队列驱动 | 舵机 + 土壤 + 拍照 + 存记录 + 上报 |
| `task_bt_sensor` | 2 | 512 | 1 s | 周期上报温度/湿度/电压/雨况 |
| `task_housekeeping` | 1 | 512 | 1 s | 滴灌状态机 + OLED 刷新 |

- 内核：FreeRTOS 10.3.1（CMSIS-RTOS v1 包装），tick = 1 kHz，堆 = 24 KB（heap_4），`configMAX_PRIORITIES = 7`。
- 所有任务在 `app_start()` 一处创建，创建结果逐个检查并打印剩余堆——建了什么、失败在哪只有一个答案来源。
- 慢 IO 与实时路径隔离：10 s 级的拍照只在 `task_inspect`；750 ms 的 DS18B20 转换只放在低优先级的查询/显示路径上。

### 2.3 任务间通信

| 机制 | 位置 | 用途 |
| --- | --- | --- |
| `QueueHandle_t g_q_inspect`（深度 4） | nav → inspect | 投递巡检作业，非阻塞发送（超时 0） |
| 互斥量 | `disease_inspect.c` | 保护 16 条巡检记录，nav / bt_cmd 可能并发写 |
| `volatile` 完成标志 | nav ↔ inspect | 巡检结束握手，nav 跨轮轮询，不等待 |
| 串口行队列（4 × 256 B / 路） | ISR → 任务 | 中断里组帧，整行为单位入队，队列满计 `drop` |

## 3. 硬件

| 模块 | 器件 / 型号 | 接口 |
| --- | --- | --- |
| 主控 | STM32F407VET6（LQFP100，512 KB Flash / 192 KB RAM，立创·天空星核心板） | — |
| 电机驱动 | TB6612（原理图 U13），2 路直流减速电机 | TIM4 PWM + 4 路方向 GPIO |
| 循迹 | 3 路红外（LM393 比较器） | GPIO 上拉输入 |
| 测距 | HC-SR04 超声波 | GPIO 触发 + 回波轮询 |
| 温湿度 | DS18B20（1-Wire）；土壤湿度电阻式探头 | 单总线 / ADC |
| 雨滴 | 雨滴传感器模拟输出 | ADC |
| 执行器 | 舵机（土壤探头升降）、水泵继电器、蜂鸣器、左右转向灯 | TIM3 PWM / GPIO |
| 显示 | SSD1306 128×64 OLED | I2C1（0x3C） |
| 视觉 | ESP32-CAM（独立固件做病害分类） | USART2 115200 |
| 遥控 | HC-05 蓝牙串口 | USART3 9600 |

### 3.1 引脚分配

以 `app/board.h` 与各模块初始化代码为准：

| 功能 | 引脚 | 配置 |
| --- | --- | --- |
| 左电机 PWM / 右电机 PWM | PD14 / PD15 | TIM4 CH3 / CH4，20 kHz（ARR 4200） |
| 左电机方向 | PB13（DIR1）/ PB12（DIR2） | 推挽输出 |
| 右电机方向 | PB14（DIR1）/ PB15（DIR2） | 推挽输出 |
| 循迹 左 / 中 / 右 | PC0 / PC5 / PC4 | 上拉输入（白线 = 0，黑底 = 1） |
| 超声波 TRIG / ECHO | PB0 / PB1 | 输出 / 下拉输入 |
| 舵机 | PC9 | TIM3 CH4，50 Hz，500–1500 µs |
| DS18B20 | PB9 | 单总线（寄存器级位操作） |
| OLED SCL / SDA | PB6 / PB7 | I2C1，100 kHz |
| 土壤湿度 | PA0 | ADC1_IN0（校准：空气 1038，水中 607） |
| 雨滴 | PA1 | ADC1_IN1（阈值 2300） |
| 电池电压 | PA6 | ADC1_IN6，分压后采样 |
| 水泵继电器 | PE2 | 推挽输出，高电平触发 |
| 蜂鸣器 | PA5 | PNP 驱动，低电平响 |
| 转向灯 左 / 右 | PD8 / PD9 | 推挽输出 |
| 调试日志 | PA9 / PA10 | USART1，115200 8N1（printf 重定向） |
| ESP32-CAM | PD5 / PD6 | USART2，115200 8N1 |
| 蓝牙 | PB10 / PB11 | USART3，9600 8N1 |

时钟：HSI 16 MHz → PLL（M=8，N=84，P=2）→ **SYSCLK 84 MHz**，APB1/APB2 = 42 MHz（定时器时钟 84 MHz）。不使用外部晶振。

### 3.2 原理图

![智能车主板原理图](hardware/schematic/smart-car-schematic.png)

- [smart-car-schematic.pdf](hardware/schematic/smart-car-schematic.pdf) — 整车板级原理图（A3，含电机驱动、循迹、超声波、蓝牙、电源、OLED 等模块）
- [core-board-schematic.pdf](hardware/schematic/core-board-schematic.pdf) — 天空星核心板原理图（9 页）

## 4. 核心实现

### 4.1 循迹：三路红外 + P 控制

三个探头给出 3 bit 状态，按组合映射为 -2…+2 的横向误差，左右轮速度差动：

| 传感器状态（左中右） | 误差 | 动作 |
| --- | --- | --- |
| 0 0 0 | — | 丢线：按上次方向搜索 |
| 0 1 0 | 0 | 直行 |
| 1 1 0 | -1 | 微左转 |
| 1 0 0 | -2 | 强左转 |
| 0 1 1 | +1 | 微右转 |
| 0 0 1 | +2 | 强右转 |
| 1 1 1 | 0 | 十字 / T 口（交由十字逻辑处理） |

```c
left  = BASE + KP * error;   /* BASE=45, KP=10 */
right = BASE - KP * error;   /* 单轮限幅 18…70 */
```

右轮存在机械差异，`MOTOR_RIGHT_TRIM = 92%` 做软件校准，避免直行画弧。

### 4.2 避障：扫描式，跨轮推进

检测到障碍（< 200 mm，低于 150 mm 时蜂鸣器连续报警）后，进入 11 个相位的跨轮状态机：**刹停 → 原地左转 90° → 逐方向扫描 → 选最远方向 → 转向 → 前进**。

- 每 15 ms 的轮次只推进一步，动作之间用「进入时刻 + 时长」判断，绝不在循环里 `vTaskDelay`。
- 5 个方向，每步约 20°/140 ms；每方向测 3 次（间隔 40 ms）取最大值，抑制单次回波抖动。
- 超声波采用**有界轮询**：等 ECHO 变高、变低各设 6 ms 硬上限（≈1 m 量程），单次最坏约 12 ms，仍在 15 ms 节拍内。
- 常规巡航时，测距每 4 轮（60 ms）触发一次，其余轮次零等待、沿用上次结果。
- 绕行后最多 300 轮（4.5 s）搜索白线，找不到则回到循迹状态重试。

### 4.3 十字路口与巡检

```mermaid
stateDiagram-v2
    [*] --> TRACKING
    TRACKING --> CROSS_DETECT: 三路全黑，连续 3 轮去抖
    TRACKING --> AVOIDING: 距离小于 200 mm
    CROSS_DETECT --> WAIT_INSPECT: 当前路口在巡检点内
    CROSS_DETECT --> CROSS_PASSING: 非巡检点
    WAIT_INSPECT --> CROSS_PASSING: 巡检完成 / 12 s 超时
    CROSS_PASSING --> TRACKING: 驶过路口 500 ms
    AVOIDING --> TRACKING: 绕行完成并找到线
```

- 十字判定跨轮累加：单轮只采样一次并刹停，连续 3 轮命中才确认；20 轮（300 ms）仍不确认则回退循迹，防止把斜贴的黑胶带误判成路口。
- 确认后由 `task_nav` 以 **0 超时**把 `inspect_job_t{cross_num}` 投进队列，然后继续通过路口——拍照是别人的事。
- `task_inspect` 的作业顺序：舵机下压 → 停 500 ms → 读土壤湿度 → 抬起 → ESP32-CAM 拍照（超时 10 s）→ 存记录 → 蓝牙 `$D` 报文 → 置完成标志。
- `task_nav` 在 `NAV_WAIT_INSPECT` 里保持刹停并跨轮轮询完成标志，最多等 800 轮（12 s），超时强制起步，避免一个坏掉的摄像头把车钉死在路口。
- 巡检点可配置：`g_inspect_points[] = {2, 4}` 表示只停第 2、4 个路口；数组为空则每个路口都巡检。

### 4.4 自动滴灌：状态机 + 三重约束

`irrigation_step()` 由 housekeeping 任务每 1 s 调一次，内部**不允许任何阻塞调用**，节拍完全交给调用者：

```
IDLE --(湿度 < 30% 且非雨天)--> PUMPING --(泵 3 s)--> COOLDOWN --(10 s)--> IDLE
```

- 雨天抑制：连续 3 次检测到降雨才置位，避免雨滴探头上一滴水造成误判。
- 每 24 h 重置计数；单日最多浇水 5 次，超限只打印告警不动作。
- 继电器有效电平由 `RELAY_ACTIVE_LOW` 一处配置（本车 PE2 高电平触发），换硬件只改宏。

### 4.5 通信

三路串口职责分离，接收路径统一成「中断组帧 → 队列 → 任务解析」：

| 串口 | 用途 | 波特率 | 协议 |
| --- | --- | --- | --- |
| USART1 | 调试日志（printf） | 115200 | 文本，`[E]/[W]/[I]/[D][模块]` |
| USART2 | ESP32-CAM | 115200 | 发 `P` → `PONG`；发 `C` → `类别,置信度,标签`（超时 10 s） |
| USART3 | 蓝牙 HC-05 | 9600 | 行协议，见下表 |

**蓝牙协议（MCU 收）**

| 命令 | 动作 | 回复 |
| --- | --- | --- |
| `FWD` | 前进（50%） | `$A,FWD,OK` |
| `BACK` | 后退（40%） | `$A,BACK,OK` |
| `LEFT` / `RIGHT` | 原地转 | `$A,LEFT,OK` / `$A,RIGHT,OK` |
| `STOP` | 双轮刹车 | `$A,STOP,OK` |
| `SHOT` | 投递一次手动巡检 | 无（结果走 `$D`） |
| `SENSOR` | 立即补报一次传感器 | `$S,...` |
| 其他 | 拒绝 | `$A,?,NAK` |

**主动上报（MCU 发）**

| 报文 | 格式 | 频率 |
| --- | --- | --- |
| 传感器 | `$S,温度×10,土壤湿度%,电压cV,是否下雨` | 1 s |
| 病害 | `$D,路口号,类别ID,置信度%,标签` | 每次巡检 |

行接收器在 `HAL_UART_RxCpltCallback` 里逐字节拼帧，遇到回车/换行把整行投进队列；溢出或队列满时丢整帧并累加 `drop` 计数，保证解析侧永远拿到完整行。

### 4.6 显示与传感器

- OLED 两页轮播（每 5 s 切页）：第 0 页电压 / 温度 / 土壤湿度，第 1 页是否下雨 / 病害类别与置信度；只重绘数值区，避免整屏刷新造成闪烁。
- DS18B20 用 GPIO 寄存器级位操作实现 1-Wire 时序（480 µs 复位、70 µs 采样、读写时隙），不依赖外部库。
- 电池电压：12 位 ADC → 分压还原 → 以 0.01 V（cV）为单位上报，精度满足低电量提醒。
- 土壤湿度用两点校准线性映射：空气 1038、水中 607，超出区间钳位到 0–100%。

### 4.7 实时性预算（15 ms 一个节拍）

| 措施 | 效果 |
| --- | --- |
| 超声波有界轮询 + 60 ms 分频 | 单次最坏 12 ms，且只有 1/4 的轮次发生 |
| 巡航日志 8 轮分频（120 ms） | 控制环日志占比从「每轮约 2.6 ms」降到约 2% |
| 蜂鸣器「开 → 到点关」跨轮处理 | 替代阻塞 100 ms 的 `buzzer_warning()` |
| 十字确认、避障、巡检等待全部跨轮 | 控制环内没有 `vTaskDelay`、没有无上限 `while` |
| 慢活（拍照、舵机、转换）全部交给低优先级任务 | 最高优先级任务的最坏阻塞可控 |

## 5. 目录结构

```text
.
├── app/                  应用层：导航、电机、传感器、通信、显示
│   ├── app_main.c        任务创建与系统启动（唯一入口）
│   ├── auto_nav.c/.h     循迹 + 避障 + 十字 + 巡检状态机
│   ├── motor.c/.h        TIM4 PWM + 方向控制 + 右轮校准
│   ├── tracking.c/.h     三路红外读取
│   ├── esp32_cam.c/.h    ESP32-CAM 行协议
│   ├── disease_inspect.c 巡检记录 + 互斥保护
│   ├── bluetooth.c/.h    蓝牙命令/上报任务
│   ├── irrigation.c/.h   滴灌状态机
│   ├── uart.c/.h         串口行接收器（ISR + 队列）
│   ├── oled.c/.h         SSD1306 驱动 + 中文字库
│   ├── one_wire.c/.h     DS18B20 单总线时序
│   ├── adc.c / soil_moisture.c / rain_sensor.c  模拟量采样与标定
│   ├── servo.c / buzzer.c / led_indicator.c     执行器
│   └── board.h           引脚定义 + 日志宏 + DWT 微秒延时
├── Core/                 STM32CubeMX 生成：时钟、GPIO、USART、TIM、FreeRTOS 启动
├── Drivers/              STM32F4 HAL + CMSIS
├── Middlewares/          FreeRTOS 10.3.1
├── cmake/                CMake 工具链文件与 CubeMX 源列表
├── hardware/             原理图与器件手册（见第 7 节）
├── practice/             学习阶段的单模块练习，不参与主固件编译
├── smart_car.ioc         CubeMX 工程文件
├── CMakeLists.txt        顶层构建脚本
├── CMakePresets.json     Debug / Release / UartTest 三套预设
└── STM32F407XX_FLASH.ld  链接脚本
```

## 6. 编译与烧录

### 6.1 工具链

| 依赖 | 说明 |
| --- | --- |
| `arm-none-eabi-gcc` | GNU Arm 工具链（本项目在 GNU Tools for STM32 上构建） |
| CMake ≥ 3.22 | `CMakePresets.json` 里工具链、生成器、产物目录都已配置好 |
| Ninja | 预设默认生成器 |
| ST-Link / pyocd / STM32CubeProgrammer | 烧录，任选其一 |

### 6.2 构建

```bash
# Debug
cmake --preset Debug
cmake --build --preset Debug

# Release（-Os，体积更小）
cmake --preset Release
cmake --build --preset Release
```

产物为 `build/Debug/smart_car.elf`（Debug 构建：text 59.4 KB / data 0.96 KB / bss 29.3 KB）。

用 CLion 打开仓库根目录即可，预设会自动出现在配置列表中；`make` 用户也可以直接用 CubeMX 生成的 `Makefile`。

### 6.3 烧录

```bash
pyocd flash -t stm32f407ve build/Debug/smart_car.elf
```

或使用 STM32CubeProgrammer / ST-Link Utility 打开 elf 文件下载。

### 6.4 串口测试固件

`UART_TEST_BUILD=ON` 会编译一个只跑 USART1 回显任务的测试固件，不启动任何业务模块，用来单独验证串口链路：

```bash
cmake --preset UartTest
cmake --build --preset UartTest
```

### 6.5 运行

1. 用 USB-TTL 接 PA9/PA10，115200 8N1 打开串口，能看到启动日志和 `free heap` 统计；
2. 上电后 OLED 显示第一屏，`task_nav` 延后 500 ms 启动，等外设稳定后再发车；
3. 蓝牙配对 HC-05（9600）后发送 `FWD`/`STOP` 验证遥控链路。

## 7. 硬件资料

| 文件 | 内容 |
| --- | --- |
| [hardware/schematic/smart-car-schematic.pdf](hardware/schematic/smart-car-schematic.pdf) | 整车板级原理图（A3） |
| [hardware/schematic/smart-car-schematic.png](hardware/schematic/smart-car-schematic.png) | 同上，预览图 |
| [hardware/schematic/core-board-schematic.pdf](hardware/schematic/core-board-schematic.pdf) | 天空星核心板原理图（9 页） |
| [hardware/datasheets/DS18B20-datasheet-zh.pdf](hardware/datasheets/DS18B20-datasheet-zh.pdf) | DS18B20 数据手册（中文对照） |
| [hardware/datasheets/DS18B20-annotated.pdf](hardware/datasheets/DS18B20-annotated.pdf) | DS18B20 时序标注 |

> 引脚以代码 `app/board.h` 为准；原理图中的网络标号对应参考设计版本，实物接线以代码为准。

## 8. 后续可做

- **日志编译期分级**：`LOG_LEVEL` 宏让低级别日志在预处理阶段消失，发布版只保留 E/W，关键路径零 `printf`。
- **温度服务化**：把 750 ms 转换收敛到一个低优先级的所有者任务，其他任务只读带时间戳的快照，消除同一 1-Wire 总线被多任务并发访问的风险。
- **参数外置**：KP、速度、巡检点、湿度阈值收到一个配置结构体，便于现场标定而不重新编译。
- **可测试性**：把状态机和协议解析抽成不依赖 HAL 的纯函数，配主机侧单元测试与 CI 编译检查。

## 9. 说明与许可

- 工程由 STM32CubeMX 6.15.0 生成，`.ioc` 已保留；用户代码集中在 `USER CODE` 区域与 `app/`，重新生成不会覆盖。
- `Drivers/`（ST HAL、CMSIS）与 `Middlewares/`（FreeRTOS）遵循各自目录内的许可证；`app/` 与 `Core/` 中的业务代码为本项目实现，仅供学习与面试展示引用，转载请注明出处。
