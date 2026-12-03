# HANDOFF — 工创赛麦轮小车（ESP32-S3 + K230D）

> 生成时间：2026-12-03
> 当前分支：`main`
> 最近已推送提交：`6a22ac6`（夹爪开合按钮 + 物料盘柔启动/调速）
> **注意：工作区有一大批未提交改动（固定物料盘大改），见下方“未提交改动”。**

---

## 1. 当前系统能做什么

- 麦轮底盘：手动遥控、8 路模拟量 PID 循迹、定步盲走、里程计。
- 5 轴步进（1/16 细分）：M1~M4 底盘 + M5 升降；升降有 `z_min/z_max` 软限位。
- CH0 底座：MG996R 180° 位置舵机，绝对角度 0~180°；**慢速缓动**。
- CH8 夹爪：MG996R 180° 位置舵机，绝对角度 0~180°；**保持快速响应**。
- CH4 物料盘：**已取消**。物料盘固定在车架，不再旋转。
- 固定物料盘 3 个槽位由底座角度定位：默认 **96° / 140° / 180°**。
- K230：MATERIAL / RING 识别与控制台文本对位提示；MODE_TRAY 保留但已不使用。
- 自动流程：三取三放、横线盲走、颜色台账选槽、调试/比赛双模式。
- Web：状态监视、舵机目标+确认、Z 限位标定/复位、夹爪零位/示教/复位、固定盘槽位角度。

---

## 2. 硬件与关键参数

| 项目 | 值 |
|---|---|
| 主控 | ESP32-S3，ESP-IDF v6.1（兼容 5.2+），FreeRTOS 1000Hz |
| 底盘 | O 型麦轮；轮径 80mm、轴距 167mm、轮距 220mm |
| 步进 | DRV8825，1/16 细分；M1 GPIO3/46，M2 17/18，M3 12/11，M4 14/13，M5 15/16 |
| EN | 底盘 GPIO42，升降 GPIO41；**低电平使能** |
| I2C | SDA GPIO8 / SCL GPIO9，400kHz；TCA9548A @0x70，RESET GPIO40 |
| TCA 通道 | CH0 ADS1115@0x48（探头5~8），CH1 ADS1115@0x49（探头1~4），CH2 LU9685 |
| LU9685 | @0x40，探测失败试 0x00；CH0 底座，CH8 夹爪；CH4 已不用 |
| K230 | PORT1 = UART1，GPIO40(TX)/GPIO41(RX)，115200 8N1，共地 |
| K230 视觉 | VGA 640×480，RGB565，ST7701 640×480；物料/靶环 ROI |
| 协议 | `A5 5A | ver 0x01 | type | seq | len | payload | CRC8`（CRC 不含同步字） |

### 舵机 PWM
LU9685 单字节角度 `[ch, 0~180]`，芯片内部 50Hz（20ms 帧）：

- 0°=0.5ms，45°=1.0ms，90°=1.5ms，135°=2.0ms，180°=2.5ms。

不要尝试从 ESP32 直接发 PWM，写角度即可。

### 当前关键参数
- `tray_angles[3] = {96, 140, 180}`（底座角度，固定物料盘三槽）。
- `z_min = -160000` 微步（默认，允许上电后向下点动）。
- `z_max = 160000` 微步。
- `z_ground_pick = 96000`、`z_tray = 40000`、`z_ground_place = 96000`（默认，需实测）。
- `gripper_open = 120°`、`gripper_closed = 60°`、`gripper_min_deg = 0°`。
- 底座缓动：`SERVO_SLOW_STEP_DEG=1`，`SERVO_SLOW_STEP_MS=30`（约 33°/s）。
- 夹爪不走缓动：`s_slow_enabled[CH8]=false`。
- 配置版本：`COMP_SETTINGS_VERSION = 14`；升级后旧 NVS 标定自动作废。

---

## 3. 已修改文件（未提交批次）

```text
README.md
docs/ARCHITECTURE.md
docs/DRIVER_API.md
main/app_config.h
main/lu9685.c
main/lu9685.h
main/manipulator.c
main/manipulator.h
main/competition.c
main/competition.h
main/settings.c
main/web_page.h
main/web_server.c
k230/servo_align.py
```

**不要提交：**
- `k230/from_Gemini.py`（本地参考脚本，按用户要求忽略）
- `.security/`
- `main/photo.jpg`

---

## 4. 本轮核心改动

### 4.1 取消 CH4 物料盘转盘
- Web 删除 CH4 舵机卡片、槽位按钮、慢转、点动面板、K230 视觉对中模块。
- 删除自动流程的 `SOURCE_INDEX` 转盘分度。
- 固定物料盘：第 n 个物料放到 `manipulator.tray_angles[n]`。
- 靶环站按颜色台账找到槽位后，底座转到对应 `tray_angles[slot]` 取料。
- `tray_controller` 仅保留颜色台账（`mark_loaded/mark_empty/find_color`），不再驱动 CH4。
- 比赛启动时自动 `tray_controller_set_zero()` 清空台账并置零有效。

### 4.2 底座慢速缓动
- `lu9685_move_deg()` 对 CH0 不再立即写目标，改为后台任务逐度缓动。
- 新增 `lu9685_pos_move_active(ch)`；`manipulator` 等待缓动完成后再加 `base_settle_ms`。
- CH8 夹爪 `s_slow_enabled=false`，恢复原来的快速写入。
- 急停 `lu9685_pulse_stop_all()` / `lu9685_hold_all()` 会立即停止缓动。

### 4.3 Web 舵机控制
- 滑块/±1/滚轮/中位**只改目标**，不再直接下发。
- 新增 CH0/CH8 的“确认运动”按钮，确认后才调用 `/api/servo`。
- `srvPending` 防止 50ms 状态轮询把未确认的目标覆盖。
- 固定物料盘 3 个输入框 `tray0/tray1/tray2` + 三个快捷按钮“转到槽0/1/2” + 保存按钮。
- 快捷按钮直接使用输入框当前值，让底座慢速转到该槽位。

### 4.4 Z 轴
- 上电软限位为 `[z_min, z_max]`，不再固定 `[0, z_max]`。
- `z_set_min` / `z_set_max`：记录当前位置为限位；**限位优先级最高**，动作 Z 超出会被自动夹紧。
- `z_reset`：恢复默认 Z 限位与动作高度。
- 设 Z 零点时同步平移 `z_min/z_max`。
- 动作 Z 必须 ≤ `z_max`，否则批量保存会被拒绝或夹紧。

### 4.5 夹爪
- `gripper_zero`：记录闭爪零位下限 `gzmin`。
- `teach gopen/gclose`：记录当前角度到 Flash。
- `gripper_open/close`：转到示教角度。
- `gripper_reset`：恢复 120/60/0 并转到 120° 张开角。
- 夹爪快速响应，不缓动。

---

## 5. 自动流程（固定盘）

```text
SOURCE_TRAVEL → BRAKE → IDENTIFY → ALIGN → SOURCE_PICK_LOAD
  PICK_AND_LOAD 脚本：
    GRIPPER_OPEN → BASE_PICK → Z_GROUND_PICK → GRIPPER_CLOSED
    → Z_TRANSPORT → BASE_TRAY(tray_angles[picked]) → Z_TRAY
    → GRIPPER_OPEN → Z_TRANSPORT → BASE_STOW
  picked++：
    <3 → 盲走 source_step_mm 到下一物料
    =3 → 盲走 source_exit_mm 回黑线 → TARGET_TRAVEL

TARGET_TRAVEL → BRAKE → IDENTIFY → ALIGN → TARGET_SELECT
  find_color(slot) → BASE_TRAY(tray_angles[slot]) 取料
  → TARGET_PLACE（UNLOAD_AND_PLACE）
```

注意：已不再进入 `SOURCE_INDEX`；状态枚举/名称里仍保留，但无转换。

---

## 6. 遇到的坑 / 重要经验

1. **LU9685 不是 PCA9685**：单字节角度命令，芯片内部生成 0.5~2.5ms PWM。
2. **位置舵机不能靠写一次高速目标**：会带动车体猛晃。CH0 用 1°/30ms 缓动，CH8 保持快。
3. **缓动是非阻塞的**：`lu9685_move_deg()` 立即返回；必须用 `lu9685_pos_move_active()` 等待，
   否则机械臂会在舵机没到位时进入下一步。
4. **Web 轮询会覆盖滑块**：已确认目标前用 `srvPending` 阻止状态回写。
5. **Z 最高点曾被动作 Z 拒绝**：旧逻辑要求动作 Z ≤ `z_max`，导致“设最高点没效果”。
   现在限位优先，动作 Z 自动夹紧并有明确反馈。
6. **配置版本一升，旧标定全丢**：v14 之后必须重新标定。
7. **K230 的 MODE_TRAY / 黑胶带方案已放弃**：目标点曾改为 320/160、ROI 上方 1/3，
   但最终改成固定物料盘；相关 ESP 逻辑已删除，K230 脚本里仍保留未使用的 TRAY 模式。
8. **K230 阈值是用户现场改过的**（`TRAY_THRESHOLDS`），不要随意覆盖。
9. **构建环境**：Git Bash 直接跑 `idf.py` 会因 MSYSTEM 报 “MSys/Mingw no longer supported”。
   可用 PowerShell profile，或 venv Python + `runpy` 并先 `os.environ.pop('MSYSTEM')`。
10. **GitHub**：remote 为 `ssh.github.com:PeterGriffin945/gzhu_xiaogongxun.git`；
    不要把 `from_Gemini.py`、`.security/`、`main/photo.jpg` 加进去。

---

## 7. 构建 / 烧录

最近一次构建：`helloworld.bin = 0xEEF90`，0 warning / 0 error，app 分区剩余 36%。

PowerShell 方式：

```powershell
. 'C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1'
cd E:\xiaogongxun_codes\helloworld
idf.py build
idf.py -p COMx flash monitor
```

K230 需要把 `k230/servo_align.py` 重新拷贝到板子运行。

---

## 8. 下一步待办

1. **烧录 + 重新标定**：
   - Z 零点 → 最低点/最高点 → 运输角；
   - 固定物料盘 `tray0/1/2` 验证 96/140/180 是否对准；
   - `z_tray` 高度校准（松爪物料刚好落盘）；
   - `gopen/gclose/gzmin` 重新示教。
2. **实车验证三取三放**：
   - 第 1/2/3 个物料是否分别进入槽 0/1/2；
   - 靶环站颜色台账选槽是否正确；
   - 底座慢速缓动是否还会晃、节拍是否可接受。
3. **K230**：
   - 重新上传 `servo_align.py`；
   - 校验 MATERIAL / RING 阈值、ROI、`mcx/mcy/rcx/rcy`；
   - MODE_TRAY 已无用，可后续清理。
4. **提交当前未提交改动**，建议 commit message：
   `feat(tray): 取消 CH4 转盘，固定物料盘 3 槽角度 + 底座慢速缓动`
5. **文档收尾**：
   - `docs/DRIVER_API.md` 仍有部分旧 CH4/tray vision 描述；
   - `README.md` 已更新主要章节，建议通读一遍。
6. 可选：
   - 清理 `tray_vision_*` / `tray_speed_angle` 等已废弃配置字段；
   - 把底座缓动速度做成可调参数；
   - 增加一键“恢复全部标定”功能。
