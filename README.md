# 工创赛麦克纳姆轮小车 · ESP32-S3 + K230 视觉

> 本文档是项目唯一说明文档，合并并取代了原 `HANDOFF.md`、`docs/ARCHITECTURE.md`、
> `docs/DRIVER_API.md` 中重复的内容。
> 更新时间：2026-12-05 · 分支：`main`

---

## 1. 项目现状

ESP32-S3（ESP-IDF 6.1 / FreeRTOS 1000Hz）麦克纳姆轮工程车，K230D 视觉板通过 UART
二进制协议协作，网页做调试与标定。

当前能完成：

- **底盘**：手动遥控、8 路模拟量 PID 循迹、定步盲走、里程计。
  纯循迹模式检测到横线会自动停车并切回手动（8 路全黑 + 连续 3 帧，避免弯道误停）。
- **步进**：5 轴 DRV8825，1/16 细分；M1~M4 底盘 + M5 升降；Z 软限位、S 形加减速。
- **舵机**：CH0 底座 180° 位置舵机（慢速缓动）、CH8 夹爪 180° 位置舵机（快速响应、
  闭爪零位下限）。CH4 物料盘已取消，物料盘固定为 3 槽，由底座 `tray_angles[3]` 定位。
- **自动流程（三趟）**：绕赛道循迹 3 次，每趟源站取 1 件、靶站放 1 件；
  三趟的源站/靶区盲走距离按“第一件距离 + (n-1)×间距”递增。
  另有一键抓取单件/两件、一键摆放（K230 识别圆环、从托盘取料放到地面）用于调试。
- **视觉**：物料/圆环识别、准星下发、左右/上下翻转、视觉对位；盲走后找不到物料时
  支持瞬时提示小步试探 + 四向十字微扫。
- **Web 调试台**：顶部常驻状态条、快捷调试卡、分区导航、统一调试日志，
  以及手动遥控、循迹/PID 在线调参、舵机、标定流程、参数汇总/位姿记录。

当前构建：

- `helloworld.bin = 0x102AF0`（约 1.01 MiB），2MB Flash / 1500K app 分区剩余 **31%**。
- `main/` 约 11,457 行 C/H；`k230/` 约 1,712 行 Python（含历史参考脚本）。
- `idf.py build` 通过；网页内嵌 JS 已做语法与 DOM 引用校验。

> 说明：硬件行为未变；本次改动完成编译验证，但**尚未做实车冒烟**。
> 烧录后建议按第 9.3 节做一轮手动/循迹/标定回归。

---

## 2. 本次重构进展（2026-12-05）

目标：在不改变控制算法、默认标定值和对外协议的前提下，删除死代码、收敛重复参数、
合并复制逻辑，并把 Web 调试台重排为“调试优先”。

### 2.1 删除的死代码

- **K230 阈值/ROI 配置链**（整条从未被调用）：
  `k230_vision_config_t`、`K230_VISION_FLAG_*`、`k230_vision_config_default()`、
  `k230_link_set/get_vision_config()`、`settings_save/load_k230_vision()`、
  NVS `k230vis` blob、`VISION_MSG_CONFIG` 枚举。`0x05` 编号保留为废弃占位。
- **LU9685 零调用 API**：`lu9685_address/set_mode/get_mode/get_limits_deg/step_deg/
  move_timed/get_target_angle`，以及只服务于 `move_timed` 的 `ARM_BASE_*` 宏。
- **托盘视觉分度死路径**：`tray_controller_begin/complete_vision_index()`、
  `s_vision_index` 分支、`tray_controller_invalidate/configure/forward_steps()`。
- **零调用访问器**：`chassis_invalidate_lift_limits`、`tca_available`、
  `ads1115_is_ready/get_voltage`、`line_follow_get_error`、`competition_debug_mode`、
  `manipulator_last_error/current_step`、`settings_last_save_ok`、
  `stepper_get_move_remaining`。`stepper_set/get_dir_invert` 保留（README 中的排障入口）。
- **未使用宏**：`SERVO_PWM_FRAME_MS`、`SERVO_PULSE_MIN/MAX_US`、
  `SERVO_BASE_TRAVEL/MIN/MAX_DEG`、`SERVO_GRIPPER_TRAVEL_DEG`、`WIFI_MAX_RETRY`、
  `ARM_BASE_SPEED_ANGLE_DEFAULT` 等。`SERVO_BASE_STOP_DEG` 仍在使用，保留。
- **未使用 include**：`main.c` 的 `<stdio.h>`/`esp_system.h`、`ads1115.c` 的 `<math.h>`、
  `k230_link.c` 的 `<string.h>`。
- **状态快照字段**：`last_command_seq`、`last_rx_seq`、`crc_errors`、`wheel_mps[]`、
  `sensor_seq`。
- **枚举值**：`COMPETITION_SOURCE_INDEX`、`COMPETITION_ERROR_CALIBRATION`，
  同步更新名称表（删后仍一一对应）。

### 2.2 参数收敛为单一真源

- 机械臂默认 Z / 夹爪角度 / Z 限位边界集中为 `competition.c` 顶部宏：
  `DEFAULT_Z_*_STEPS`、`DEFAULT_GRIPPER_*`、`Z_LIMIT_BOUND_STEPS`、`Z_MIN_TRAVEL_STEPS`。
- 托盘默认值 75/2200/300 与合法范围集中到 `tray_controller.h`：
  `TRAY_DEFAULT_*`、`TRAY_*_MIN/MAX`。
- ADS 采样周期 `chassis.c` 改用 `ADS_REFRESH_MS`，不再写 `0.012f`。
- Wi-Fi hostname / AP 信道 / 最大连接数 / 扫描上限集中到 `app_config.h`。
- `app_config.h` 分节标题由“整步模式”改为“1/16 细分”。

### 2.3 复制逻辑合并

- `manipulator.c`：`start_gripper()` + `start_base()` 合并为 `start_servo(channel, ...)`。
- `line_follow.c`：黑白判定统一为 `black_margin()`；新增 `line_follow_black_mask()`，
  chassis / competition / web 三处不再各写一遍位掩码循环。
- `lu9685.c`：删除 CH0/CH8 与全通道循环重复的初始化块。
- `settings.c`：NVS 打开/写/commit/关闭收敛为 `nvs_write_blob()` / `nvs_read_blob()`。
- `web_server.c`：8 处 JSON 响应统一为 `send_json()`；两个权限判断合并为
  `manual_allowed_common()`；Z 限位夹紧复用 `manipulator_clamp_z_targets()`。
- `competition.c`：枚举删除后重排；默认值与限位边界改为宏；`set_z_limits` 复用
  `manipulator_clamp_z_targets()`。

### 2.4 修复：默认对位速度无法通过自身校验

原代码 `align_speed_sps` 默认 **700**，但 `valid_config()` 下限是
`50 × WHEEL_MICROSTEP = 800`，新机保存标定会被整体拒绝。现统一为：

- `VISION_ALIGN_MIN_SPS = 700`、`VISION_ALIGN_DEFAULT_SPS = 700`；
- 运行时视觉对位仍夹紧到 700；盲走仍按配置值（700~10000）执行；
- 网页提示与文档同步为 700。

### 2.5 Web 调试台重排

新增/调整：

- **顶部状态条**（吸顶）：连接/IP/轮询延迟、底盘模式、急停、K230 在线与模式、
  比赛状态与进度、升降 Z、8 路黑线数、里程。
- **快捷调试卡**：急停/解除、手动/循迹、执行本站、跳过本站、抓一个、一键摆放、
  K230 识别、里程清零；按钮禁用状态与原按钮同步。
- **分区导航**：取料装盘 / 运动控制 / 循迹 PID / 机械臂舵机 / 手动调试 / 标定 / 参数；
  平滑跳转，滚动时高亮当前分区。
- **调试日志**（右下角可折叠）：记录所有 HTTP 命令的成功/失败/错误消息与比赛状态切换；
  高频遥测（方向键、速度/PID 滑块）不刷屏。
- 长说明折叠为 `details`，减少卡片高度；页面顺序改为：快捷 → 取放 → 运动 → 循迹 →
  舵机 → 手动 → 标定 → 参数。
- 原有控件 ID、事件、HTTP 接口全部保留。

### 2.6 工程卫生

- `.gitignore` 修复行内 `#` 注释导致的 5 条失效规则；新增 `.security/`、
  `main/photo.jpg`（精确路径）。
- `.vscode/settings.json` 的 clangd 编译数据库改为 `${workspaceFolder}/build`。
- `sdkconfig.defaults` 删除由 choice 派生/不会生效的冗余行（fresh 生成结果不变）。

### 2.7 三趟比赛流程（2026-12-05）

- `competition_start()` 从“源站连抓 3 个后结束”改为**三趟循环**：
  每趟源站取 1 件装车 → 原路回线 → 循迹到靶站 → 盲走到第 n 个圆环 →
  K230 对位 → 从托盘取料放地面 → 收臂 → 回线 → 下一趟；第 3 趟放完结束。
- 三趟盲走距离：源站 = 第一件 + (n-1)×`source_step_mm`；
  靶区 = `target_enter_mm` + (n-1)×`target_step_mm`。
- 靶区放置复用已有 `MANIPULATOR_OP_UNLOAD_AND_PLACE`（取盘料 → 放到地面 →
  收臂 90°），高度用独立标定的 `z_ground_place`、角度用 `base_place`；
  启动前置检查同时要求 `z_ground_place < z_transport`。
- 三趟固定使用车上 1 号槽（代码下标 `tray_angles[0]`），
  取料 `mark_loaded(0)`、放完 `mark_empty(0)`；
  靶站不再按圆环颜色找槽，避免圆环颜色为 UNKNOWN 时误 abort。
- 启动时自动打开底盘/升降 EN、清掉残留动作；不再拦标定确认、Z 零点、K230 在线，
  点了“启动完整比赛”就直接进入流程（设备缺失会在流程中超时/报错）。
- 网页增加三趟距离标定（senter/tenter/tstep）、第 n/3 趟进度提示，
  启动按钮改为“启动完整比赛（三趟）”。

---

## 3. 目录结构

```
helloworld/
├── main/                     # ESP32-S3 固件（扁平模块，按职责分层）
│   ├── app_config.h          # 硬件引脚 / I2C 地址 / 机械尺寸 / 速度默认值（唯一硬件入口）
│   ├── main.c                # 初始化顺序、低频健康检查
│   ├── stepper.c/.h          # 5 轴 DDS 脉冲、S 形加减速、开环定步
│   ├── mecanum.c/.h          # O 型麦轮逆运动学
│   ├── i2c_bus.c/.h          # I2C + TCA9548A
│   ├── ads1115.c/.h          # 双 ADS1115 乒乓采样
│   ├── lu9685.c/.h           # 舵机板（位置舵机缓动 / 连续舵机定时点动）
│   ├── line_follow.c/.h      # 8 路加权 PID + 黑白掩码
│   ├── station_detector.c/.h # 横向站点线检测（去抖/重武装）
│   ├── chassis.c/.h          # 100Hz 手动/循迹/定步仲裁、升降、里程
│   ├── vision_protocol.c/.h  # A5 5A 帧 / CRC8 / 流式解析
│   ├── k230_link.c/.h        # UART、命令/ACK、准星、翻转、结果
│   ├── manipulator.c/.h      # 取放动作脚本
│   ├── tray_controller.c/.h  # 托盘槽位颜色台账 + 调试分度
│   ├── competition.c/.h      # 比赛状态机、配置、超时
│   ├── safety.c/.h           # 全局急停锁存
│   ├── settings.c/.h         # NVS 持久化
│   ├── wifi_sta.c/.h         # STA + AP 兜底 + 扫描诊断
│   ├── web_server.c/.h       # HTTP 接口
│   ├── web_page.h            # 内嵌单页调试台（HTML/CSS/JS）
│   └── CMakeLists.txt
├── k230/
│   ├── servo_align.py        # 现役 DNK230D 入口（UART1/GPIO40/41、VGA、ST7701）
│   ├── protocol.py           # 通用协议实现
│   ├── vision.py             # 通用视觉处理器
│   ├── main.py               # 通用 QVGA/UART2 入口
│   ├── config.py             # 通用参数
│   └── from_Gemini.py        # 历史参考脚本（不参与部署）
├── build/                    # 生成物，已忽略
├── CMakeLists.txt
├── sdkconfig.defaults
└── README.md                 # 本文档（唯一说明）
```

> 已删除：`HANDOFF.md`、`docs/ARCHITECTURE.md`、`docs/DRIVER_API.md`。
> 历史内容仍可从 git 记录取回。

---

## 4. 快速开始

### 4.1 编译 / 烧录（Windows）

Git Bash 直接调用 `idf.py` 容易触发 MSys/Mingw 路径问题，推荐 PowerShell：

```powershell
# 按本机实际 ESP-IDF 路径加载环境（示例）
. 'C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1'
cd <repo-root>
idf.py build
idf.py -p COMx flash monitor
```

本机验证用的最小环境（Git Bash 内调用 PowerShell）：

```bash
powershell.exe -NoProfile -Command '
  $env:IDF_PATH="E:\esp\v6.1\esp-idf";
  $env:IDF_TOOLS_PATH="E:\Espressif\tools";
  $env:IDF_PYTHON_ENV_PATH="E:\Espressif\tools\python\v6.1\venv";
  $env:ESP_IDF_VERSION="6.1.0";
  $env:PATH="E:\Espressif\tools\xtensa-esp-elf\esp-15.2.0_20251204\xtensa-esp-elf\bin;E:\Espressif\tools\cmake\4.0.3\bin;E:\Espressif\tools\ninja\1.12.1;$env:PATH";
  & "E:\Espressif\tools\python\v6.1\venv\Scripts\python.exe" `
    "E:\esp\v6.1\esp-idf\tools\idf.py" build
'
```

> 如果 `build/` 是从别的路径拷来的，CMake 会报 `CMakeCache.txt directory ... different`。
> 删除 `build/` 后重新构建（`build/` 是生成物，可安全删除）。

### 4.2 K230

- 现役板型：DNK230D，运行 `k230/servo_align.py`（拷到板子作为 `main.py` 运行）。
- 阈值/ROI/过滤参数在 `servo_align.py` 顶部“现场参数”区，ESP 不再下发。
- 触摸屏右下角有 **「一键发车 START」** 按钮：点一下 K230 连发 3 帧 START，
  ESP 收到后等价于点网页“启动完整比赛”（急停锁存/流程运行中会忽略）。
- 抓取动作确认启动后，ESP 下发 FLASH，K230 **整屏亮该物料颜色 3 秒**
  （红/绿/蓝），随后自动回到摄像头预览。
- 触摸初始化失败只禁用按钮，不影响视觉/串口；换固件/板型可调 `TOUCH(0)`。
- 改完网页/固件后浏览器 **Ctrl+F5** 强刷。

### 4.3 Wi-Fi

- STA 连接 `app_config.h` 中的 `WIFI_SSID/WIFI_PASS`；串口会打印 IP。
- 连不上时自动开 AP `mecanum-car` / `mecanum123`，默认 `http://192.168.4.1/`。
  凭据只在 `app_config.h` 维护，本文不再复述。

---

## 5. 硬件接线

| 项目 | 值 |
|---|---|
| 主控 | ESP32-S3，ESP-IDF 6.1（兼容 5.2+），FreeRTOS 1000Hz |
| 底盘 | O 型麦轮；轮径 80mm、轴距 167mm、轮距 220mm |
| 步进 | DRV8825，1/16；M1 3/46，M2 17/18，M3 12/11，M4 14/13，M5 15/16（STEP/DIR） |
| 使能 | 底盘 EN GPIO42，升降 EN GPIO41；**低电平使能（锁轴）**，上电默认拉高释放 |
| I2C | SDA GPIO8 / SCL GPIO9，400kHz；TCA9548A @0x70，RESET GPIO40 |
| TCA 通道 | CH0 ADS1115@0x48（探头 5~8）；CH1 ADS1115@0x49（探头 1~4）；CH2 LU9685 |
| LU9685 | @0x40（探测失败试 0x00）；CH0 底座、CH8 夹爪；CH4 仅保留调试分度 |
| K230 串口 | K230 UART1：TX GPIO40 / RX GPIO41；ESP UART1：TX GPIO43 / RX GPIO44；115200 8N1，共地 |
| K230 屏幕/相机 | ST7701 640×480；摄像头 VGA 640×480 RGB565（servo_align.py） |

### 5.1 舵机通道

| 通道 | 用途 | 类型 | 说明 |
|---|---|---|---|
| CH0 | 底座 | MG996R 180° 位置舵机 | 绝对角度 0~180°，每 30ms 走 1°（约 33°/s） |
| CH4 | 物料盘 | MG90S 连续旋转 | 固定物料盘方案下比赛不用；网页调试命令仍可点动 |
| CH8 | 夹爪 | MG996R 180° 位置舵机 | 绝对角度 0~180°，快速响应，有闭爪零位下限 |

---

## 6. 系统架构

### 6.1 分层

- **驱动层**：stepper / i2c_bus / ads1115 / lu9685 / mecanum
- **控制层**：chassis / line_follow / station_detector
- **视觉层**：vision_protocol / k230_link
- **任务层**：manipulator / tray_controller / competition / safety
- **服务层**：settings / wifi_sta / web_server / web_page.h

### 6.2 任务与中断

| 核 | 执行体 | 周期 | 优先级 | 栈 |
|---|---|---|---|---|
| 中断 | GPTimer 50µs ISR（5 路相位累加 + 计步） | 20kHz | 硬件 3 | — |
| Core 0 | `step_ramp` 速度斜坡 | 1ms | 12 | 4KB |
| Core 0 | `k230_link` UART 收发/心跳 | 20ms | 4 | 4KB |
| Core 0 | `settings` NVS 防抖保存 | 500ms 轮询 | 2 | 4KB |
| 未绑定 | `wifi_sup` Wi-Fi 监督 | 事件/轮询 | 3 | 4KB |
| Core 1 | `chassis` 控制环 | 10ms | 6 | 4KB |
| Core 1 | `ads_sample` 8 路采样 | 12ms | 4 | 4KB |
| Core 1 | `competition` 状态机 | 10ms | 3 | 8KB |
| Core 1 | `srv_pulse` 舵机点动计时 | 5ms | 3 | 4KB |
| — | HTTPD / Wi-Fi 事件 | 事件 | IDF 默认 | httpd 12KB |

### 6.3 控制链路

```
Web/HTTP ──► chassis(手动/循迹/定步) ──► mecanum ──► 4 轮目标步频 ──┐
ADS1115 ──► 8 路电压 ──► line_follow PID ──► ω ───────────────────┤
K230 ──► 检测帧 ──► competition 状态机 ──► manipulator/tray/chassis ┤
                                                                    ▼
                                              stepper 目标速度 ──► 1kHz S 形斜坡
                                                                    ▼
                                              20kHz GPTimer ISR ──► STEP 脉冲 + 位置计数
```

- **手动**：方向键只给方向，四轮步频峰值归一化到 `chassis_base_speed`。
- **循迹**：基础航速 = `chassis_base_speed`；PID 输出转向；丢线不停车。
- **升降**：开环定步，带 `[z_min, z_max]` 软限位；点动/定步互斥。
- **急停**：锁存后清脉冲、停底盘/升降、取消舵机定时并中止比赛；锁存期间运动接口 423。

### 6.4 并发与锁

| 锁 | 保护对象 | 说明 |
|---|---|---|
| `s_lock`（比赛互斥） | 比赛状态/配置/零点 | HTTP 与比赛任务共用 |
| `s_control_mux`（自旋锁） | 模式、速度指令、升降指令、代次 | 100Hz 控制环与 HTTP |
| `s_move_mux`（自旋锁，ISR 也用） | 目标速度、相位、定步进度 | ISR 与斜坡任务 |
| 托盘递归锁 | 槽位台账/分度过程 | 比赛任务与 HTTP |
| I2C 互斥锁 | “选 TCA 通道 + 事务”原子性 | 所有 I2C 器件 |
| ADS 数据锁 | 8 路电压缓存 | 采样任务与读取方 |
| settings 互斥锁 | NVS blob | 保存任务与 HTTP |

锁顺序：比赛锁 → 底盘控制锁 → 步进 move 锁；托盘锁 / I2C 锁不反向获取比赛锁。

### 6.5 单位

- 200 整步/圈 × 16 = **3200 微步/圈**；约 **15,670 微步/(m/s)**，1 微步 ≈ 0.064mm。
- 单轴限速 **10,000 微步/秒**（20kHz tick、每 tick 最多一个脉冲，约 0.64m/s）。
- 底盘默认 **2400 微步/秒（150 整步）**，范围 800~4800；
  升降默认 6400 微步/秒（400 整步），范围 1600~10000。
- 默认加速度 19200 微步/秒²；起步 960 微步/秒；Z/舵机单位见第 11 节。

---

## 7. 比赛流程

### 7.1 状态机

`competition_state_t`（21 个）：

```
MANUAL, ARM_STOW, SOURCE_TRAVEL, SOURCE_BRAKE, SOURCE_PREP,
SOURCE_IDENTIFY, SOURCE_ALIGN, SOURCE_PICK_LOAD,
TARGET_TRAVEL, TARGET_BRAKE, TARGET_IDENTIFY, TARGET_ALIGN,
TARGET_SELECT, TARGET_PLACE, PLACE_READY, PLACE_ONE, PLACE_STOW,
BLIND_MOVE, DEBUG_PAUSE, FINISHED, ABORTED
```

错误码：`NONE, VISION_LINK, VISION_TIMEOUT, ALIGNMENT, TRAY, MANIPULATOR, CHASSIS,
SENSOR, SERVO, TIMEOUT, MANUAL_STOP`。

### 7.2 完整比赛：三趟（每趟取 1 放 1）

三趟 = 绕赛道循迹三次。第 n 趟（n=1/2/3）的盲走距离：

- 源站：`sside` 横向 + `sfwd` 纵向（**均为 mm**；任一非 0 时；另一项可为 0），
  两项都为 0 时用 `source_enter_mm`；在此基础上再加 `(n-1) × source_step_mm`。
- 靶区：`target_enter_mm + (n-1) × target_step_mm`（正=前进）。

```
MANUAL → ARM_STOW（夹爪张开 → Z 运输位 → 底座 90°）

第 n 趟：
→ SOURCE_TRAVEL：循迹到源站横线 → SOURCE_BRAKE
→ BLIND_MOVE：盲走到第 n 个物料（距离见上）
→ SOURCE_PREP：Z 运输位 → 底座 base_pick(0°) → 等 base_settle_ms
→ SOURCE_IDENTIFY：K230 MATERIAL；稳定后 SOURCE_ALIGN 对位
→ SOURCE_PICK_LOAD：取 1 件，装 1 号槽（`tray_angles[0]`；PICK_AND_LOAD，结束在 90°）
→ 回零后：先向视野下（底盘左）70mm，再向视野左（底盘前）70mm；
    位置模式，途中横线直接忽略
→ BLIND_FORWARD：按正常底盘速度盲走 2 秒（不看横线、不循迹）
→ TARGET_TRAVEL：2 秒结束自动恢复循迹，识别靶站横线 → TARGET_BRAKE
→ BLIND_MOVE：盲走到第 n 个圆环
→ TARGET_IDENTIFY：K230 RING → TARGET_ALIGN 视觉对位
→ TARGET_SELECT：确认本趟装的 1 号槽（`tray_angles[0]`）有料
→ TARGET_PLACE：从托盘取料 → 底座 base_place(0°) → 降到 z_ground_place →
    松开 → 升回运输位 → 收臂 90°（UNLOAD_AND_PLACE）
→ n<3：回零后同样左 70mm / 前 70mm（忽略途中横线）
→ BLIND_FORWARD：同样盲走 2 秒 → SOURCE_TRAVEL：自动恢复循迹

n=3 放置完成 → BLIND_MOVE：连续倒退 3×source_step_mm + 70mm 到原停车点
→ RETURN_HOME：不停车，继续倒退找第一条横线；
   看到横线立即停车（不进入抓取）→ 等轮子停稳 → 原地后退 90mm → FINISHED
```

- 源站/靶站横线由 8 路探头识别；**每个区域只认第 1 条横线**。
- 取/放回零后**不是原路倒退**，固定按摄像头视野方向脱离：
  **视野下 = 底盘左 70mm（dx=-70）→ 视野左 = 底盘前 70mm（dy=+70）**。
  两段都用位置模式，期间不启用站点检测。
- 70/70 走完不是立即循迹，而是进入 `BLIND_FORWARD`：**按正常底盘速度盲走 2 秒**
  （`COMPETITION_BLIND_FORWARD_MS`，直行、不看横线、不循迹），2 秒结束才
  `chassis_stop()` 并自动切回 `TARGET_TRAVEL` / `SOURCE_TRAVEL`。
  这样先甩开本区域的第 2/3 条横线，避免刚回线时 PID 找不到线而原地绕圈。
  比赛期间纯循迹自己的 8 路全黑停车检测关闭，统一由比赛状态机判站。
- 这两段 70/70 是开环轮步直走，不按里程计回原点；打滑会累积误差，需要实车验证。
- `station_ignore_mm` / `signore` 现在仅为旧字段保留；回零逻辑已改为固定 2 秒盲走。
- 第三趟放完后不直接结束：位置模式连续**倒退** `3 × source_step_mm + 70mm`
  到原停车点（默认 `source_step_mm=150` 时约 520mm），**到点不停车**；
  随后进入 `RETURN_HOME` 继续倒退，边走边找第一条横贯探头的横线
  （最多再退 500mm）。看到横线**只停车、不抓料**，等轮子停稳后
  **原地再后退 90mm**，进入 `FINISHED` 停车。这段是开环直退，不循迹。
- 启动只检查急停/是否已在运行；K230 在首次识别时断链才会中止，
  标定确认/Z 零点/执行器静止不再拦截启动。

### 7.3 一键抓取 / 一键摆放

- `pick_once`：`ARM_STOW → SOURCE_PREP → SOURCE_IDENTIFY → SOURCE_ALIGN →
  SOURCE_PICK_LOAD → FINISHED`，抓当前车前 1 个，装 `tray_angles[0]`。
- `pick_two`：同上，抓完第 1 个后盲走 `source_step_mm` 到第 2 个，再抓 1 个；
  共 2 个后 `FINISHED`。装 `tray_angles[2] → [1]`。
- `place_start`（每次只放 1 件）：
  ```
  PLACE_READY：夹爪张开 → Z 工位上 → 底座 0°
  → TARGET_IDENTIFY：K230 RING 识别圆环
  → TARGET_ALIGN：与取料相同的视觉对位
  → PLACE_ONE：按底座角度从小到大选 1 个已装槽 → 取料 → 放 0° 地面
  → PLACE_STOW：收臂回零位（90° / Z 运输位）
  → 切回 PID 循迹（CHASSIS_MODE_LINE），比赛状态回到 MANUAL
  ```
  已装槽位来自取料时记录的托盘颜色台账；台账为空（断电等）时回退
  1 号槽（`tray_angles[0]`）。放完 1 件后不会继续抓第 2 件；
  托盘还有料时，再点一次“一键摆放 1 件”才会放下一件。

### 7.4 调试暂停（旧逐站流程）

仅在“人工调试”模式启动时进入（此时 `s_lap_mode=false`，执行旧的逐站取料流程，
不做三趟靶区循环）。循迹检测到源站横线后进入 `DEBUG_PAUSE`：

```
TRAVEL ──横线──► DEBUG_PAUSE
                    ├─ execute（物料站）→ SOURCE_PICK_LOAD → …
                    └─ resume/skip → 定步跨线 → 回到原 TRAVEL
```

暂停期间放行 `/api/move`、`/api/lift`、`/api/servo` 与托盘调试命令；
点“跳过本站/恢复循迹”会先定步跨出横线（1500 微步 ≈ 96mm），再重置站点检测。

### 7.5 启动条件

- 完整三趟流程 `competition_start()`：**只要求当前没有流程在跑、急停未锁存**。
  启动后自动打开两路 EN、停掉残留动作；不再检查标定确认、Z 零点、K230 在线、
  执行器静止。设备/视觉缺失会在后续状态里超时或报错。
  三趟循环只在**全自动模式**；人工调试模式启动的是旧的逐站取料流程。
- 一键抓取/摆放：只要求 K230 在线、急停未锁存、没有流程在跑；
  固件自动打开底盘/升降 EN，不检查标定确认/Z 零点；不会自己循迹。

---

## 8. 视觉与 K230

### 8.1 摄像头安装映射

摄像头在车体上 **旋转 90°**：

- 图像 X 偏差 `dx = cx - target_x` → 底盘前后（`Vy`）：
  `dx<0`（画面左）→ 前进；`dx>0` → 后退。
- 图像 Y 偏差 `dy = cy - target_y` → 底盘左右（`Vx`）：
  `dy<0`（画面上）→ 右移；`dy>0` → 左移。
- 远距 kp=2.0，最大 700 微步/秒；接近准星（|dx| 或 |dy| < 50px）kp=1.0、
  最大 600 微步/秒（抑制麦轮惯性）。方向反了改 `VISION_SIGN_VY/VX` 或网页
  `xsign/ysign`。
- 视觉丢失 >250ms 停车；状态超时 24s 中止。
- 进入物料识别时准星设为 `material_target_cx/cy`；圆环识别设为 `ring_target_cx/cy`。

### 8.2 识别搜索（仅盲走到站的物料站）

- 偶发 1 帧 `detected`（尚未 stable）也记录方向，朝该方向小步 10mm / 300 微步/秒
  试探；提示 2s 内有效，每次检测给一步。
- 无提示时十字微扫：左 25 → 回 → 右 25 → 回 → 前 30 → 回 → 后 30 → 回，
  每步停 300ms 再识别。
- 稳定 detected → 立即刹车转 `SOURCE_ALIGN`；8 步或总搜索 30s 仍无 → `ABORTED`。
- 首次原地 `pick_once/pick_two` 不做搜索，只等原 12s 超时。

### 8.3 K230 串口协议

帧格式（CRC 只覆盖 `ver..payload`，不含同步字）：

```
A5 5A | ver 0x01 | type | seq | len | payload | CRC8(0x07)
```

| type | 方向 | payload |
|---|---|---|
| `0x01` COMMAND | ESP→K230 | 1 字节模式：0 IDLE / 1 MATERIAL / 2 RING / 3 TRAY |
| `0x02` HEARTBEAT | 双向 | 空，500ms |
| `0x03` ACK | K230→ESP | `seq, mode` |
| `0x04` TARGET | ESP→K230 | 6 字节：x/y/region 各 uint16 LE |
| `0x05` CONFIG | — | **已废弃**，编号保留不复用 |
| `0x06` FLIP | ESP→K230 | 1 字节：bit0 左右翻转，bit1 上下翻转 |
| `0x07` FLIP_STATE | K230→ESP | 1 字节：当前翻转状态 |
| `0x08` FLASH | ESP→K230 | 3 字节：color + 时长 ms（uint16 LE）；整屏亮物料颜色 |
| `0x09` START | K230→ESP | 0/1 字节：触摸屏“一键发车”请求，ESP 会去重后启动比赛 |
| `0x10` DETECTION | K230→ESP | 11 字节：mode/color/flags/cx/cy/area/conf/reserved |

- flags：bit0 detected / bit1 stable / bit2 inside（准星方框内）。
- ESP 心跳每 500ms 重发 TARGET 和 FLIP；K230 复位后自动恢复。
- 结果新鲜度 400ms，链路在线判定 1500ms。
- C 侧接收上限 `VISION_MAX_PAYLOAD=64`；通用 `protocol.py` 为 32；
  当前实际帧最大 11 字节，现役 servo_align 允许 ≤64。

### 8.4 K230 端入口

- **现役 DNK230D：`k230/servo_align.py`**（UART1 / GPIO40/41、VGA 640×480、ST7701）。
  支持 TOUCH 一键发车、FLASH 全屏颜色和原有命令/心跳/检测帧。
- `k230/main.py + protocol.py + vision.py + config.py`：通用 QVGA 320×240 / UART2 版本，
  支持 COMMAND/HEARTBEAT/ACK/DETECTION，不支持 TARGET/FLIP/触摸/FLASH；仅作参考。
- `k230/from_Gemini.py`：历史参考脚本，无任何代码导入，不参与部署。
- 若切到通用 QVGA 版本，默认准星要从 320/240 改为 160/120。

---

## 9. Web 调试台

### 9.1 页面结构（调试优先）

- **顶部状态条**：连接/IP/延迟、底盘模式、急停、K230、比赛状态、Z、黑线数、里程。
- **快捷调试卡**：常用动作直达；按钮置灰跟随对应原按钮。
- **分区导航**：取料装盘 / 运动控制 / 循迹 PID / 机械臂舵机 / 手动调试 / 标定 / 参数。
- **调试日志**：右下角可展开；记录命令成功/失败、错误消息、比赛状态切换；
  高频遥测不记录。所有卡片的长说明默认折叠。
- 页面顺序：快捷 → 取料装盘 → 运动控制 → 循迹 PID → 机械臂舵机 → 手动调试 →
  标定流程 → 参数汇总。

### 9.2 常用操作

- **方向键**：按住持续运动，松开立即停止；只给方向，实际轮速由“底盘航速”决定。
- **底盘航速 / 升降速度**：实时滑块，界面同时显示微步与整步换算。
- **手动 / PID 循迹**：一键切换；纯循迹遇到横线自动停车并回手动。
- **PID 调参卡**：8 路探头条上方显示**左/右**（勾选“探头安装顺序反转”时左右互换）；
  `err` 徽标显示**偏左/偏右/居中**，并提示修正方向。
  拖动或松开滑块会立即下发；也可点 **“⚡ 应用 PID（立即生效）”**。
  PID 只在“PID 循迹”模式下参与控制；手动模式只保存参数不影响轮速。
- **EN 开关**：底盘/升降独立；关闭即释放力矩。
- **升降点动**：按输入步数单步上升/下降（默认 500 微步）。
  手动/标定移动**不受软限位阻挡**；比赛内部动作仍走带限位接口。
- **一键到工位**：标定卡片和手动卡片都有“工位上 / 工位下 / 工位中 / 靶区放置”
  按钮，按已保存的 Z 直接定步到位；不会修改标定值。
  前端发送的是**绝对目标 Z**，由固件按实际当前位置计算差值，避免网页旧 `zpos`
  导致相对步数方向算反。工位下/中若未低于工位上，按钮会提示先重新标定。
- **Z 零点**：只有点“把当前设为工位上/零点”才会把当前位置定为 0。
  保存其它工位不会改零点；若新工位超出旧限位，保存时会自动扩展 `z_min/z_max`。
- **舵机**：滑块/±1/滚轮只设目标，点“确认运动到该角度”才慢速转动。
- **急停**：顶部按钮或运动卡片按钮；锁存后需显式“解除急停”。

### 9.3 标定流程（1~10 步）

单位：Z 是 **1/16 微步**（16 微步 = 1 整步）；舵机是绝对角度 0~180°。
“确认执行”后才运动；“确定保存”才写入 Flash。

1. 上电/底座 90°/升到最高点（工位上）：Z 行 ▲ 上升 → 确定保存；
   点“把当前设为工位上/零点”；点“设为最高点”。
2. 底座转到 **0°（赛道取料位）** → 确定保存。
3. 下降到工位下（刚好夹料）→ 确定保存；点“设为工位下/最低点”。
4. 夹爪张开 → 确定保存。
5. 夹爪夹紧 → 确定保存；可设闭爪零位。
6. 升回工位上（纯点动，不保存）。
7. 转到**物料盘唯一标定槽**（`tray_angles[0]`，示例 102°）→ 确定保存。
8. 下降到工位中（盘面）→ 确定保存。
9. 松开夹爪 + 升回工位上（纯移动）。
10. 转回收臂位 90° → 确定保存。

> 三趟流程只用 `tray_angles[0]` 这一个槽位；`tray_angles[1]/[2]` 保留在配置里
> 仅给一键调试/旧流程用，网页不再单独标定。

补充项：三趟盲走距离、视觉基准/容差、K230 翻转、高级参数。
其中**靶区放置 Z**（`zplace`）在高级参数里填，不得高于工位上（可相等），三趟靶区放置用它。
三趟取/放回零后固定 **视野下=底盘左 70mm → 视野左=底盘前 70mm**，
位置模式忽略途中横线；随后 **盲走 2 秒**，时间到才自动恢复循迹。
最后点“保存全部标定”（等价 `/api/competition/config?confirm=1`）。

#### 巡线 → 第 1 个物料盲走

- **从巡线向右走多少 mm** → `source_side_mm`（正 = 右移）。
- **向右走完后再往前走多少** → `source_forward_mm`（mm）。
- 两项都为 0 时回退旧的 `source_enter_mm`（纯前进）。
- 填好后可直接点 **“✔ 确认执行：向右 sside mm → 向前 sfwd mm”**：
  先保存这两项到 Flash，再先向右、再向前各走一段；可只填其中一项。

#### 三趟源站间距 `source_step_mm`

1. 车停在 1 号物料处，点“在 1 号物料处里程清零”；
2. 手动遥控到 2 号物料处；
3. 点“到 2 号物料后记录里程 Y 为间距”，把里程 Y 写入 `source_step_mm` 并保存。
   第 3 个物料应位于 2×该间距处；靶区对应间距用 `tstep`。

#### 三趟源站 / 靶区距离

网页“补充 · 三趟盲走距离”里标定：

- **源站第一件**：优先 `sside`（右移 mm）+ `sfwd`（前进 mm）；两项都为 0 时用
  `senter`（纯前进 mm）。
- **源站间距**：高级参数里的 `sstep`（`source_step_mm`，正=前进）。
- **靶区第一件**：`tenter`（`target_enter_mm` mm）；**靶区间距**：`tstep`
  （`target_step_mm` mm）。

第 n 趟（n=1/2/3）：

```
源站盲走 = 源站第一件 + (n-1) × sstep
靶区盲走 = tenter + (n-1) × tstep
```

建议先手动把车停在横线后，分别量到第 1 个物料/圆环与第 2 个物料/圆环的距离，
得到“第一件”和“间距”，填入后点“保存盲走参数到 Flash”。

#### 重要限制

- **工位下/工位中必须低于工位上**（`zpick/ztray < ztrans`）；
  若录成相等或更高，网页会警告，三趟启动也会拒绝。
- 三趟只用 `tray_angles[0]`；该角度不要等于赛道取料位 0°，否则旋转无意义。
  其余 `tray_angles[1]/[2]` 仅保留给一键调试。
- 实际标定值以网页“参数汇总”为准，不要直接看代码默认值。

### 9.4 保存与恢复

- PID/阈值/极性/加速度/速度/舵机中位：约 2s 防抖写 NVS；也可“立即保存到 Flash”。
- 机械臂/舵机标定：`tuning/comp`，保存时同时记录确认状态。
- “参数汇总”可复制全部标定；“标定文本导入”直接粘贴这段 `key = value` 文本
  （自动映射 `z_ground_pick`、`tray_angles[0]`、`station.min_black` 等写法）。
  Z 零点仍需按当次物理姿态重设。网页不再生成/要求 JSON 数组。
- 位姿记录保存在浏览器 `localStorage`（`armPoseLogV1`），换浏览器/清缓存会丢。

---

## 10. HTTP API

全部为 GET，返回 JSON（`{"ok":1}` 表示成功；错误为 `{"ok":0,"msg":...}`）。
完整注册路由见 `main/web_server.c` 的 `uris[]`。

| 路径 | 作用 / 主要参数 |
|---|---|
| `/` | 调试台页面 |
| `/api/status` | 遥测：模式、速度、EN、阈值/PID、8 路电压与黑白、舵机、Z、轮步、急停、WiFi |
| `/api/move?vx&vy&w` | 手动速度（400ms 看门狗） |
| `/api/mode?m=0/1` | 手动 / PID 循迹 |
| `/api/en?chassis&lift` | 底盘/升降使能 |
| `/api/lift?v=` | 升降点动（只取符号） |
| `/api/lift_step?steps=` | 升降定步 |
| `/api/servo?ch&a=` | 位置舵机绝对角度 |
| `/api/servo_pulse?ch&speed_angle&duration_ms&stop` | 连续舵机定时点动 |
| `/servo_center?ch&a=` | 舵机中位校准 |
| `/servo_stop` | 取消全部舵机点动 |
| `/api/line?kp&ki&kd&om&accel&inv&rev&base&th` | PID/加速度/极性/顺序/基础航速/阈值 |
| `/thresh?th=` | 黑白阈值 |
| `/speed?chassis&lift`（别名 `/api/speed`） | 底盘/升降速度 |
| `/api/stop` | 停止运动 |
| `/api/estop` / `/api/estop/clear` | 急停锁存 / 解除 |
| `/api/competition` | 比赛状态/配置/视觉/翻转/里程 |
| `/api/competition/cmd?cmd=...` | 启动/中止/抓取/摆放/标定/托盘/夹爪/里程等命令 |
| `/api/competition/config?...&confirm=1` | 保存机械臂/视觉/盲走/站点配置 |
| `/api/competition/teach?step=...` | 示教当前角度/Z 到指定项 |
| `/api/k230?hm&vm` | K230 左右/上下翻转 |
| `/settings?save=1` | 立即保存调参 |

`cmd` 常用值：`start`、`abort`、`pick_once`、`pick_two`、`place_start`、
`z_zero`、`z_reset`、`z_set_min`、`z_set_max`、`debug&on=0/1`、`execute`、
`resume`、`vision`、`odom_reset`、`step_from_odom`、`reticle`、`tray_*`、
`gripper_open/close/reset/zero`。

---

## 11. 参数 / 持久化

### 11.1 关键默认值

- **Z**（微步）：运输 0、地面抓取 96000、盘内 40000、靶区放置 96000；
  软限位 -160000 ~ 160000；最小行程 1600。
  三趟流程要求 `z_ground_pick / z_tray` **低于**工位上；
  `z_ground_place` 不得高于工位上（允许相等，例如放料位就在运输高度）。
- **底座**：`base_stow=90`、`base_pick=0`、`base_tray=180`、`base_place=0`；
  `tray_angles={96,140,180}`。
- **夹爪**：张开 120、夹紧 60、零位下限 0。
- **稳定/速度**：`base_settle_ms=700`、`gripper_settle_ms=300`、
  `lift_speed_sps=6400`。
- **视觉**：`material_target=320/240`、`ring_target=320/240`、容差 8px；
  `align_speed_sps=700`（合法 700~10000，视觉对位夹紧 700）；
  `align_nudge_mm/max_align_iterations` 保留字段，当前速度对位不用。
- **三趟盲走**：`source_side_mm=0`、`source_forward_mm=0`、
  `source_enter_mm=150`、`source_step_mm=150`；
  `target_enter_mm=150`、`target_step_mm=150`。
  第 n 趟源站 = 第一件距离 + (n-1)×`source_step_mm`；
  靶区 = `target_enter_mm` + (n-1)×`target_step_mm`。
  取/放回零后固定 **左 70mm → 前 70mm**（位置模式，忽略途中横线），
  随后 **盲走 2 秒**，时间到才自动恢复循迹；
  `source_exit_mm` 只保存/校验，不参与动作。
- **靶区放置**：三趟复用 `UNLOAD_AND_PLACE`，高度用 `z_ground_place`、角度用
  `base_place`，放完收臂到 90°。`z_ground_place` 需在网页高级参数里标定，
  且不得高于工位上（`z_transport`，可相等），否则完整比赛拒绝启动。

### 11.2 NVS（命名空间 `tuning`）

| key | 内容 | 版本 |
|---|---|---|
| `blob` | PID/阈值/极性/加速度/底盘与升降速度/舵机中位 | v2（v1 自动迁移） |
| `comp` | 机械臂+舵机+视觉+盲走+站点标定/确认状态 | v17（v14/v15/v16 自动迁移） |
| `k2flip` | K230 左右/上下翻转 | v1 |
| `k230vis` | 旧版 K230 阈值 blob，**已不再读写**，可忽略 | 旧 |

- 急停会使 Z 零点失效；重新启动前要重新“设工位上/零点”。
- 网页“确定保存”立即写 `comp`。

---

## 12. 已知问题 / 待办

1. **无自动化测试**：验证靠编译 + 台架/实车；协议与状态机靠静态审查。
2. **全开环**：无编码器，位置=指令脉冲；轮子打滑/丢步无反馈，Z 轴依赖人工零点。
3. **软件脉冲上限 10kHz**：1/16 细分下极速约 0.64m/s。
4. **循迹丢线不停车**：保持上次转向继续前进；断线/反光有冲出去风险（比赛连续性取舍）。
5. **K230 多入口并存**：servo_align.py 为现役；main.py（QVGA/UART2）与
   from_Gemini.py（历史参考）仍在仓库。切通用版时注意准星 160/120。
6. **托盘部分配置未接线**：`tray_speed_angle/tray_index_ms/tray_soft_ms/tray_vision_*`
   等字段目前只保存/校验/上报，固定物料盘方案不使用；`tray_controller_configure()`
   已删除。CH4 调试分度命令仍保留。
7. **`tray_angles[0]` 文案 96° vs ≈102°**：代码默认 96，部分注释/网页写 ≈102；
   以网页“参数汇总”/NVS 实车标定为准。
8. **Web 无鉴权、全 GET**：只适合隔离局域网/热点；公网暴露需加 POST/Token/CSRF。
9. **单网络**：仅一个 SSID + AP 兜底，不支持多 AP 记忆。
10. **升降动作超时**：低速 1600 微步/秒下 Z 行程较长，极端配置可能触及 180s 超时。
11. **三趟取/放回零后固定左 70mm / 前 70mm 脱离**：位置模式，不按里程计回原点，
    也不做站点检测；70mm 是开环轮步，打滑会累积误差，首次实车要确认每次
    取/放后都能重新压到循迹线。若现场需要更长脱离距离，改
    `COMPETITION_POST_ACTION_LEFT_MM/FORWARD_MM`。
12. **靶区盲走到位后不做十字搜索**：若圆环不在视野内，只等 12s 后
    `VISION_TIMEOUT`；先把 `tenter/tstep` 标定准，必要时再扩展目标搜索。
13. **三趟总时限已放宽到 600s**（`COMPETITION_RUN_LIMIT_MS`）：3 次取 + 3 次放 +
    6 段盲走 + 循迹在默认速度下可能超过 6 分钟。若赛规只有 6 分钟，需提高
    `asps`（盲走速度，视觉对位仍夹紧 700）/升降速度，或按赛规把上限改回。
14. **本次重构 + 三趟流程未做实车冒烟**：烧录后先做手动/循迹/急停/舵机/标定回归，
    再用低速单趟验证源站→靶站→回线，最后跑三趟。

---

## 13. 快速定位

| 想改什么 | 看哪里 |
|---|---|
| 引脚、I2C 地址、机械尺寸、速度默认值 | `main/app_config.h` |
| 脉冲/加减速/定步 | `main/stepper.c` |
| 手动/循迹/位置仲裁 | `main/chassis.c` |
| PID、黑白判定、掩码 | `main/line_follow.c` |
| 比赛流程/超时/默认标定 | `main/competition.c` |
| 取放动作脚本 | `main/manipulator.c` |
| 托盘槽位台账/调试分度 | `main/tray_controller.c` |
| K230 协议/链路 | `main/vision_protocol.c`、`main/k230_link.c` |
| HTTP 接口 | `main/web_server.c` |
| 网页 UI | `main/web_page.h` |
| 参数持久化 | `main/settings.c` |
| K230 现场参数 | `k230/servo_align.py` 顶部 |

---

## 14. Git / 文件约定

- 分支 `main`，远端 `origin`。
- `build/`、`sdkconfig`、`sdkconfig.old`、`.bugfix/`、`.security/`、`main/photo.jpg`、
  `.merkle-snapshot.json`、`codebase-structure.md` 均已忽略；不要提交本地生成物。
- `k230/from_Gemini.py` 是已跟踪的历史参考脚本；如需修改，单独说明用途，不要与
  现场功能改动混在一起。
- 网页/固件改动后建议 `idf.py build`，再按第 9.3 节做一轮标定/动作回归。
