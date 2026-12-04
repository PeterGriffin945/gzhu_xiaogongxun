# HANDOFF — 工创赛麦轮小车（ESP32-S3 + K230D）

> 更新：2026-12-04
> 分支：`main`；远端：`origin` = `ssh.github.com:PeterGriffin945/gzhu_xiaogongxun.git`
> 最近代码提交：本次提交（纯循迹横线停车改为 8 路全黑 + 3 帧，避免误停）
> 工作区：HANDOFF 本次更新后应无功能改动；`?? .security/`、`?? main/photo.jpg` 不要提交。

---

## 1. 当前状态（能做什么）

- 麦轮底盘：手动遥控、8 路模拟量 PID 循迹、定步盲走、里程计。
  - **纯循迹模式检测到横线会自动停车**并切回 MANUAL；为避免弯道/普通线误停，
    纯循迹的判定固定要求 **8 路全黑且连续 3 帧**（比赛流程仍用配置的门限）。
    继续循迹需重新切到循迹模式。
- 5 轴步进（1/16）：M1~M4 底盘 + M5 升降；`z_min/z_max` 软限位。
- CH0 底座 180° 位置舵机，慢速缓动（1°/30ms）。
- CH8 夹爪 180° 位置舵机，快速响应；有闭爪零位下限。
- CH4 物料盘已取消；物料盘固定，3 槽由 `tray_angles[3]` 定位。
  **两趟方案**：第一趟 `pick_two` 从最里侧装起 `tray_angles[2]`（180°）→ `[1]`；
  第二趟 `pick_once` 装 `[0]`（≈102°）。完整流程仍按 `[2]→[1]→[0]`。
- 自动流程当前只做 **“赛道取料 → 装盘”**，抓满即 `FINISHED`；
  靶环 `TARGET_*` 与 `UNLOAD_AND_PLACE` 保留但不会进入。
- 网页：
  - “取料装盘”：启动/中止、一键应用标定、**一键抓取（单个物料，第二趟）**、
    **一键抓取（两件，第一趟）**、**一键摆放物料**（K230 对位圆环后
    从托盘连续取料放到 0° 地面，放完回 90°）、人工调试折叠区、视觉提示、
    执行顺序流程图与“第 n/总数 / 盲走步进”进度提示。
  - “标定流程”：1~14 步竖向流程；每步可“确认执行/确定保存”；
    Z 用 ▲/▼ 点动，舵机填目标角度；回车=执行。
    **同一标签只标定一次**：前面保存过的标签（如“升回工位上”“松开夹爪”）
    在后面重复出现时只保留一个“执行到已标定值”按钮，不再重复填写/保存。
  - “参数汇总”：所有已保存标定 + 当前位姿 + 位姿记录，可一键复制；
    **标定数组**（JSON）在保存后自动生成，可复制保存；下次粘贴到输入框点
    “应用数组”即可恢复全部标定并写入 NVS（Z 零点仍按物理位置重设）。
  - “手动调试 / 位姿记录”：CH0/CH8/Z 汇总、一键回零、记录/回放位姿。
  - 运动控制、机械臂舵机、循迹/PID 保留。
- K230：
  - 阈值/ROI/过滤参数**锁定在 `k230/servo_align.py` 顶部**，ESP 不再下发。
  - 网页只控制 **左右翻转 / 上下翻转**，K230 回传实际状态，屏幕和网页都有反馈。
  - 准星 X/Y/区域仍可由网页下发（`TARGET`），用于视觉对位。
- 视觉对位按摄像头 **旋转 90° 安装** 映射：
  - 图像 X → 底盘前后 `Vy`；图像 Y → 底盘左右 `Vx`。
  - `dx<0`（画面左）→ 前进；`dy<0`（画面上）→ 右移。
  - 远距 700 微步/秒硬限；接近准星（<50px）增益减半、限速 600 微步/秒。
  - 盲走到位后若识别不到物料，先利用**瞬时检测提示**：
    偶发 1 帧 `detected`（尚未 stable）也记录其位置，朝该方向以 10mm 小步试探，
    提示 2s 内有效；若提示消失，再做**四向十字微扫**：
    左 25 → 回 → 右 25 → 回 → 前 30 → 回 → 后 30 → 回（300 微步/秒）。
    任意时刻出现稳定 `detected` → 立即刹车并转视觉对位；8 步走完仍无则中止。
    仅“盲走到达”的识别会触发，首次原地 `pick_once/pick_two` 不搜索。

---

## 2. 硬件与接口

| 项目 | 值 |
|---|---|
| 主控 | ESP32-S3，ESP-IDF v6.1（兼容 5.2+），FreeRTOS 1000Hz |
| 底盘 | O 型麦轮；轮径 80mm、轴距 167mm、轮距 220mm |
| 步进 | DRV8825，1/16；M1 GPIO3/46，M2 17/18，M3 12/11，M4 14/13，M5 15/16 |
| EN | 底盘 GPIO42，升降 GPIO41；**低电平使能** |
| I2C | SDA GPIO8 / SCL GPIO9，400kHz；TCA9548A @0x70，RESET GPIO40 |
| TCA 通道 | CH0 ADS1115@0x48（探头5~8），CH1 ADS1115@0x49（探头1~4），CH2 LU9685 |
| LU9685 | @0x40，探测失败试 0x00；CH0 底座，CH8 夹爪；CH4 不用 |
| K230 | PORT1 = UART1，GPIO40(TX)/GPIO41(RX)，115200 8N1，共地 |
| K230 屏幕 | ST7701 640×480；摄像头 VGA 640×480 RGB565 |

### 协议（CRC 不含同步字）

`A5 5A | ver 0x01 | type | seq | len | payload | CRC8`

| type | 方向 | payload |
|---|---|---|
| `0x01` COMMAND | ESP→K230 | 1 字节模式：0 IDLE / 1 MATERIAL / 2 RING / 3 TRAY |
| `0x02` HEARTBEAT | 双向 | 空，500ms |
| `0x03` ACK | K230→ESP | `seq, mode` |
| `0x04` TARGET | ESP→K230 | 6 字节：x/y/region 各 uint16 LE（准星位置/半宽） |
| `0x05` CONFIG | ESP→K230 | 旧阈值配置帧；K230 已忽略 |
| `0x06` FLIP | ESP→K230 | 1 字节：bit0 左右翻转，bit1 上下翻转 |
| `0x07` FLIP_STATE | K230→ESP | 1 字节：当前翻转状态 |
| `0x10` DETECTION | K230→ESP | 11 字节；flags bit0 detected / bit1 stable / bit2 inside |

ESP 心跳每 500ms 重发 TARGET 和 FLIP；K230 复位后自动恢复。

---

## 3. 构建 / 烧录

Git Bash 直接跑 `idf.py` 会报 MSys/Mingw；用 PowerShell 加载 profile：

```powershell
. 'C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1'
cd E:\xiaogongxun_codes\helloworld
idf.py build
idf.py -p COMx flash monitor
```

最近构建：`helloworld.bin = 0xFCA60`，0 warning / 0 error，app 分区剩余 33%。

> 本机 Git Bash 调用 PowerShell 时需 `Remove-Item Env:MSYSTEM`，否则 idf.py 会打印 MSys 警告。

K230：把 `k230/servo_align.py` 重新拷到板子运行；阈值/ROI 改动只改该文件顶部。
ESP 网页改动后 Ctrl+F5 强刷。

---

## 4. 关键标定顺序（网页 1~14 步）

单位：Z 是 **1/16 微步**（16 微步 = 1 整步）；舵机是绝对角度 0~180°。
“确认执行”后才运动；“确定保存”才写入 Flash（并自动记录位姿）。

1. 上电/底座 90°/升到最高点（工位上）：
   - Z 行 ▲ 上升 → 确定保存；
   - 点“把当前设为工位上/零点”；
   - 点“设为最高点”（最高点可以是 0）。
2. 底座转到 **0°（赛道取料位）** → 确定保存。
3. 下降到工位下（刚好夹料）→ 确定保存；点“设为工位下/最低点”。
4. 夹爪张开 → 确定保存。
5. 夹爪夹紧 → 确定保存；可设闭爪零位。
6. 升回工位上（纯点动，不保存）。
7. 转到物料盘 1 号 → 确定保存。
8. 下降到工位中（盘面）→ 确定保存。
9. 松开夹爪 + 升回工位上（纯移动）。
10. 物料盘 2 号 → 确定保存。
11. 升回工位上（纯移动）。
12. 物料盘 3 号 → 确定保存。
13. 升回工位上（纯移动）。
14. 转回收臂位 90° → 确定保存。

补充项：底盘横线距离、视觉基准/容差、K230 翻转、高级参数。
最后点“💾 保存全部标定”确认（等价 `/api/competition/config?confirm=1`）。

### 巡线 → 第 1 个物料盲走（`sside` / `sfwd`）

网页“补充 · 盲走距离”现在只有两个输入：

- **从巡线向右走多少 mm** → `source_side_mm`（正 = `Vx>0` 右移）
- **向右走完后再往前走多少步** → `source_forward_steps`（微步，1/16 整步）

填好点“保存盲走参数到 Flash”即可。两项都填 0 时会回退使用旧的
`source_enter_mm`（纯前进距离）。

### 抓取间距 `source_step_mm` 标定（两件抓盲走距离）

在“补充 · 底盘距离”里：

1. 车停在 **1 号物料**处，点“① 在 1 号物料处里程清零”；
2. 手动遥控到 **2 号物料**处并对好（正数前进 / 负数后退会自动记录符号）；
3. 点“② 到 2 号物料后记录里程 Y 为间距”；
   → `/api/competition/cmd?cmd=step_from_odom` 把里程 Y（mm）写入
   `source_step_mm` 并保存到 NVS `tuning/comp`。

也可直接在输入框手改，再点“保存全部标定”。两件抓每抓完 1 个就按该值盲走。

### 重要限制

- **工位下/工位中应低于工位上**（`zpick < ztrans` 且 `ztray < ztrans`）。
  一键抓取已不再因此拒绝启动，但数值不对会导致不下降/反向运动，仍需正确标定。
- 物料盘三个角度必须不同，且不能等于赛道取料位 0°。
- 当前实际标定值以网页“参数汇总”为准；不要直接看代码默认值。

---

## 5. 自动流程（取料装盘）

```
MANUAL
→ ARM_STOW：夹爪张开 → Z 运输位 → 底座 base_stow(90°)
→ SOURCE_TRAVEL：循迹 → 横线 → SOURCE_BRAKE
→ BLIND_MOVE：先向右 source_side_mm，再前进 source_forward_steps 微步
  （两项都为 0 时回退旧的 source_enter_mm 前进距离）
→ SOURCE_PREP：先把 Z 升到运输位，停稳后底座转 base_pick(0°)，再等 base_settle_ms
→ SOURCE_IDENTIFY：K230 MATERIAL，等稳定颜色/置信度；
    若看不到物料：先把偶发 detected 当方向提示做 10mm 小步试探（提示 2s 有效），
    提示消失后做四向十字微扫（左/右 25mm、前/后 30mm，往返 8 步）；
    出现稳定 detected 立即停车对位，8 步走完仍无则中止
→ SOURCE_ALIGN：按 vx/vy 速度平移，进入准星/容差后停车
→ SOURCE_PICK_LOAD：
    底座 0° → 下降到 z_ground_pick → 夹爪张开 → 夹紧
    → 升 z_transport → 底座 tray_angles[2-picked] → 降 z_tray
      （完整流程从最里侧放起：180° → 140° → ≈102°，避免碰已放物料；
        两件抓只用 180° → 140°；单次抓取落 tray_angles[0]）
    → 夹爪张开 → 升 z_transport → 底座 90°
→ picked<3：BLIND_MOVE(source_step_mm) → SOURCE_PREP → …（共 3 个）
→ picked=3：FINISHED
```

一键抓取（`cmd=pick_once`）：

```
ARM_STOW → SOURCE_PREP → SOURCE_IDENTIFY → SOURCE_ALIGN
→ SOURCE_PICK_LOAD → FINISHED
```

第一趟 · 一键抓取两件（`cmd=pick_two`）：

```
ARM_STOW → SOURCE_PREP → SOURCE_IDENTIFY → SOURCE_ALIGN → SOURCE_PICK_LOAD
→ picked<2：BLIND_MOVE(source_step_mm)，停稳后 → SOURCE_PREP → …（共 2 个）
→ picked=2：FINISHED（chassis_stop 停车）
```

第二趟 · 一键抓取单个（`cmd=pick_once`）：同 pipeline，抓 1 个即 `FINISHED`，
装最外侧 `tray_angles[0]`。

- 三者启动条件已放宽：**只要求 K230 在线**（急停锁存/已有流程运行时仍拒绝）；
  点击后固件自动打开底盘 EN 和升降 EN；不再检查标定确认、Z 零点、执行器静止。
  仍不会循迹。
- **不会自己找物料**：车必须已停在第 1 个物料前；两件抓按 `source_step_mm`
  定步盲走到下一个物料后，若视野内仍无物料，会先按瞬时检测方向小步试探，
  再做四向十字微扫，找到后交给视觉对位。
- 盲走方向：`source_step_mm > 0` = 底盘前进（`Vy > 0`，即摄像头画面左侧方向），
  负数后退；每段 `BLIND_MOVE` 走完（`chassis_translation_done`）先停车再进下一轮
  `SOURCE_PREP`。
- 网页按钮只检查 K230 在线；EN 由固件自动打开。两件抓仍会校验 `sstep != 0`
  （否则两件会叠在同一位置）。
- 进度提示按 `batch` 显示“当前抓取第 n/2 个”（两件抓）或 n/1、n/3；
  盲走阶段显示“盲走步进 X mm（前进/后退）→ 准备第 n/总数 个物料”。

### 一键摆放物料（`cmd=place_start`）

点击网页“一键摆放物料”后直接自动执行，不再需要二次确认：

```
PLACE_READY：夹爪张开 → Z 工位上 → 底座 0°
→ TARGET_IDENTIFY：K230 RING 识别圆环
→ TARGET_ALIGN：与取料相同的视觉对位程序（同一套速度/符号）定位圆环中心
→ PLACE_ONE：按托盘角度“从小到大”选一个已装槽
   转底座到该槽 → 降 z_tray（工位中）→ 夹紧 → 升 z_transport（工位上）
   → 转回 base_place(0°) → 降 z_ground_pick（工位下）→ 松开
   → 升 z_transport
→ 还有物料：保持 0°/工位上，BLIND_MOVE(source_step_mm) 向前盲走
   → TARGET_IDENTIFY/TARGET_ALIGN 重新定位下一个圆环 → PLACE_ONE
→ 放完：PLACE_STOW 回收臂到 90° → FINISHED
```

- 已装物料数/槽位来自取料时记录的托盘颜色台账；**启动时不会清空台账**。
- 台账为空（例如取料后断过电）时回退第一趟的两个槽（1、2）。
- 第一次摆放前按底座角度升序排好；两件时先取角度小的槽，再取另一个。
- 两件之间的前向盲走距离复用 `source_step_mm`（网页高级参数里的物料间间距），
  若要单独标定环间距，改这个值即可。
- 启动要求 K230 在线、急停未锁存且没有流程在跑；自动打开底盘/升降 EN；
  不检查标定确认、Z 零点。
- 程序会自动驱动底盘对位圆环，运行期间不要手动干预。

调试模式：循迹到横线停车（`DEBUG_PAUSE`），人工遥控/执行/跳过；
`/api/competition/cmd?cmd=execute` 执行本站脚本。

---

## 6. 视觉对位（重点）

摄像头在车体上 **旋转 90°**：

- 图像 X 偏差 `dx = cx - target_x` → 底盘前后：
  - `dx<0`（画面左，物料在车前）→ `Vy>0` 前进；
  - `dx>0` → `Vy<0` 后退。
- 图像 Y 偏差 `dy = cy - target_y` → 底盘左右：
  - `dy<0`（画面上，物料在车右）→ `Vx>0` 右移；
  - `dy>0` → `Vx<0` 左移。

实现：`main/competition.c` 的 `update_alignment()`：

```c
#define VISION_SIGN_VY (-1.0f)
#define VISION_SIGN_VX (-1.0f)
#define VISION_NEAR_PX 50
#define VISION_NEAR_MAX_SPS 600.0f
#define VISION_FAR_MAX_SPS 700.0f

/* 盲走后搜索（update_identify） */
#define COMPETITION_SEARCH_STEP_X_MM 25.0f   /* 十字微扫：左右步长 */
#define COMPETITION_SEARCH_STEP_Y_MM 30.0f   /* 十字微扫：前后步长 */
#define COMPETITION_SEARCH_SPEED_SPS 300.0f
#define COMPETITION_SEARCH_TRIGGER_MS 300
#define COMPETITION_SEARCH_SETTLE_MS 300
#define COMPETITION_HINT_STEP_MM 10.0f       /* 瞬时检测提示：小步试探 */
#define COMPETITION_HINT_SPEED_SPS 300.0f
#define COMPETITION_HINT_TTL_MS 2000         /* 提示有效期 */
#define COMPETITION_SEARCH_TOTAL_MS 30000    /* 识别搜索总时限 */

vy = VISION_SIGN_VY * vision_x_sign * error_x * VISION_MM_PER_PX * kp / 1000;
vx = VISION_SIGN_VX * vision_y_sign * error_y * VISION_MM_PER_PX * kp / 1000;
```

- 远距：`kp=2.0`，最大 700 微步/秒（`align_speed_sps` 硬限，NVS 旧值会被压到 700）。
- 近距：`|dx|<50` 或 `|dy|<50` 时 `kp=1.0`，最大 600 微步/秒。
- 视觉丢失 >250ms 立即停车；状态超时 24s 中止。
- 如果实车方向反了：改 `VISION_SIGN_VY/VX`，或网页 `xsign/ysign` 填 -1。
- 进入 `SOURCE_IDENTIFY` 时把 K230 准星设为物料 `mcx/mcy`；
  进入 `TARGET_IDENTIFY`（含一键摆放的圆环对位）时切到圆环 `rcx/rcy`。

---

## 7. K230 视觉端

`k230/servo_align.py` 顶部“现场参数”区是唯一阈值来源，ESP **不再下发 CONFIG**。
当前文件（用户现场调过）：

- THRESHOLDS：当前单条 `(48, 85, -128, 127, -128, 127)`（现场按颜色码上报）。
- `MATERIAL_ROI = (20, 0, 600, 310)`；`RING_ROI = (40, 30, 560, 400)`
- 物料初筛：`MATERIAL_MIN_PIXELS/AREA = 350`；内部完整严格、ROI 边缘截断宽容
  （`EDGE_MIN_AREA/FILL/ASPECT`），另有右下麦轮禁区和暗色亮度拦截。
- **靶环 MODE_RING：灰度图 + 霍夫圆检测**（不再用颜色色块）：
  - `RING_CIRCLE_THRESHOLD=2500`、`RING_R_MIN=20`、`RING_R_MAX=200`、
    `RING_X_STRIDE/Y_STRIDE=2`、`RING_R_STEP=2`；现场主要调阈值和半径范围。
  - 默认选半径最大的圆（`RING_PICK_BY_DISTANCE=False`），排除麦克纳姆轮禁区。
  - 稳定判定：连续 3 帧圆心抖动 ≤25px、半径抖动 ≤15px。
  - 上报 `color=UNKNOWN`；ESP 靶环识别已允许无颜色，物料识别仍要求颜色。
  - 屏幕显示青色 RING 圆框、`circles:N` 计数；无目标时提示检查 Hough 参数。
- `STRICT_ROI=True`，无全图回退
- `PICK_BY_DISTANCE=False`（物料最大面积优先）

翻转：

- 网页“⇋ 左右翻转 / ⇅ 上下翻转” → `/api/k230?hm=..&vm=..`
- ESP 存独立 NVS（`k2flip`），发 `0x06 FLIP`；
- K230 优先 `sensor.set_hmirror()`/`set_vmirror()`，失败退回 `img.replace()`；
- K230 回 `0x07 FLIP_STATE`，状态进入 `/api/competition` 的 `flip` 字段；
- 屏幕底部 `FLIP H:x V:x`，图像本身也会翻转。

准星：

- 网页视觉区可调准星 X/Y/区域；`0x04 TARGET` 下发给 K230；
- “进入准星调节模式”后：A/D 左右、W/S 上下、Q/E 大小、Esc 退出；
- K230 屏幕显示 `X/Y/R` 和准星方框。

---

## 8. 关键参数 / 单位（代码默认值）

- `COMP_SETTINGS_VERSION = 15`（机械臂/舵机标定 NVS；v14 自动迁移，
  新增 `source_side_mm/source_forward_steps` 置 0）。
- Z：`z_transport=0`、`z_ground_pick=96000`、`z_tray=40000`、
  `z_ground_place=96000`、`z_min=-160000`、`z_max=160000`。
  - 实际以网页“参数汇总”为准；**zpick/ztray 应低于 ztrans**（通常为负）。
  - 一键摆放的落地高度用 `z_ground_pick`（网页“工位下”），底座角度用
    `base_place`（默认 0°）；旧 `UNLOAD_AND_PLACE` 仍用 `z_ground_place`。
- 底座：`base_stow=90`、`base_pick=0`、`base_place=0`（保留）；`tray_angles={96,140,180}`。
- 夹爪：`gripper_open=120`、`gripper_closed=60`、`gripper_min_deg=0`。
- 稳定/速度：`base_settle_ms=700`、`gripper_settle_ms=300`、`lift_speed_sps=6400`。
- 视觉：`material_target=320/240`、`vision_tolerance_px`（准星半宽）、
  `align_speed_sps=700`；`align_nudge_mm/max_align_iterations` 保留但速度对位已不用。
- 识别搜索（仅 `BLIND_MOVE` 到达的物料站）：
  - 每个新的瞬时 `detected` 帧（即使未 stable）记录 `cx/cy` 相对准星的偏差，
    朝该方向用小步 10mm / 300 微步/秒试探；提示 2s 内有效，每次检测给一步。
  - 没有提示时执行十字微扫：左 25 → 回 → 右 25 → 回 → 前 30 → 回 → 后 30 → 回，
    每步停 300ms 再识别。
  - 出现稳定 `detected` → 立即刹车转 `SOURCE_ALIGN`；8 步走完仍无或总搜索超 30s
    → `ABORTED`（VISION_TIMEOUT）。首次原地抓取不搜索，只等原 12s 超时。
- 盲走：`source_side_mm=0`、`source_forward_steps=0`、`source_step_mm=150`；
  `source_enter_mm` 仅作两项为 0 时的回退；`source_exit/target_*` 当前不用。
  - `source_step_mm` 同时用于两件抓的“抓完 1 个 → 下一个”间距；
    网页“补充 · 底盘距离”可直接改，点“保存全部标定”写入 NVS `tuning/comp`。
  - 正数 = 前进（`Vy > 0`），负数 = 后退。

---

## 9. 持久化

| NVS key | 内容 |
|---|---|
| `tuning/blob` | PID/阈值/速度/加速度/舵机中位，v2 |
| `tuning/comp` | 机械臂+舵机+视觉基准标定，v15 |
| `tuning/k2flip` | K230 左右/上下翻转，v1 |
| `tuning/k230vis` | 旧版 K230 阈值 blob；**已不再加载/下发**，可忽略 |

- 网页“确定保存”立即写 `comp`；参数汇总/位姿记录在浏览器 localStorage。
- 位姿记录 localStorage key：`armPoseLogV1`；换浏览器/清缓存会丢。
- 急停会使 Z 零点失效；重新启动前要重新“设工位上/零点”。

---

## 10. 已知问题 / 下一步

1. **重新标定工位下/工位中**：之前参数里 `zpick=0`、`ztray=0`，
   机械臂不会下降；最新固件会拒绝启动并提示。
2. 实车验证 90° 映射：
   - 物料在准星左 → 车应前进；在准星上 → 车应右移；
   - 若相反，改 `VISION_SIGN_VY/VX` 或网页 `xsign/ysign`。
3. 调 600/700 限速与 `VISION_NEAR_PX`，看是否还有麦轮惯性过冲。
4. 重新上传 `k230/servo_align.py`；否则翻转和 STATUS 反馈不生效。
5. 一键抓取只对位不搜索；完整 3 个流程用“启动取料装盘”。
   第一趟连续抓 2 个用“一键抓取（两件）”，第二趟 1 个用“一键抓取（单个物料）”；
   先现场标定 `source_step_mm`（相邻物料间距）；
   若盲走方向相反，把该值改成负数即可。
6. `TARGET_*` 与 `UNLOAD_AND_PLACE` 保留但当前流程不用；
   `align_nudge_mm/max_align_iterations`、`k230vis` 可后续清理。
7. 构建/烧录见第 3 节。

---

## 11. Git / 不要提交

- 分支：`main`；远端 `origin`（SSH）。
- 最近代码提交：本次提交；HANDOFF 同步更新。
- **不要提交**：
  - `.security/`
  - `main/photo.jpg`
  - `k230/from_Gemini.py` 的本地参考改动（历史上已跟踪，勿作为功能提交）

网页/固件改动完成后：`git add -u`、commit、`git push origin main`。
