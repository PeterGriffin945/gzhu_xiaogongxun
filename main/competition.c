#include "competition.h"

#include <math.h>
#include <stddef.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_timer.h"

#include "ads1115.h"
#include "app_config.h"
#include "chassis.h"
#include "line_follow.h"
#include "lu9685.h"
#include "mecanum.h"
#include "safety.h"
#include "settings.h"
#include "stepper.h"

#define COMPETITION_PERIOD_MS 10
/* 三趟：3 次取 + 3 次放 + 6 段盲走 + 循迹，实测可能超过 6 分钟。
   这里放宽到 10 分钟；若赛规有硬性时限，请按赛规改回。 */
#define COMPETITION_RUN_LIMIT_MS 600000
/* 三趟完整比赛：每趟源站取 1 件、靶站放 1 件，共 3 件 */
#define COMPETITION_LAPS 3
#define COMPETITION_IDENTIFY_TIMEOUT_MS 12000
/* 到站预备：底座 90°→0° 约 3s，再加缓动/稳定时间；10s 足够发现卡死。 */
#define COMPETITION_PREP_TIMEOUT_MS 10000

/* 盲走后的四向十字微扫：看不到物料时，以停靠点为原点依次试探
   左→回→右→回→前→回→后→回（横向 25mm、纵向 30mm，低速定步）。
   仅在 BLIND_MOVE 到达后的 SOURCE_IDENTIFY 触发；首次原地抓取不搜索。 */
#define COMPETITION_SEARCH_STEP_X_MM 25.0f
#define COMPETITION_SEARCH_STEP_Y_MM 30.0f
#define COMPETITION_SEARCH_SPEED_SPS 300.0f
#define COMPETITION_SEARCH_TRIGGER_MS 300
#define COMPETITION_SEARCH_SETTLE_MS 300
#define COMPETITION_SEARCH_STEPS 8
/* 瞬时检测提示：偶尔只有 1 帧 detected（随后被滤波/消失），
   先朝该方向小步试探；提示 2s 内有效，整体搜索 30s 封顶。 */
#define COMPETITION_HINT_STEP_MM 10.0f
#define COMPETITION_HINT_SPEED_SPS 300.0f
#define COMPETITION_HINT_TTL_MS 2000
#define COMPETITION_SEARCH_TOTAL_MS 30000

/* K230 摄像头在车体上旋转 90° 安装（实测）：
   图像 X（左右）→ 底盘前后，图像 Y（上下）→ 底盘左右。
   dx < 0（画面左）→ Vy > 0（前进）；dy < 0（画面上）→ Vx > 0（右移）。
   宏保留现场微调能力；负反馈使准星追向物料。 */
#define VISION_SIGN_VY (-1.0f)
#define VISION_SIGN_VX (-1.0f)
#define VISION_NEAR_PX 50          /* 接近准星的像素范围 */
#define VISION_NEAR_MAX_SPS 600.0f /* 近距离最大轮速，抑制麦轮惯性超调 */
#define VISION_FAR_MAX_SPS 700.0f  /* 远距离最大轮速（视觉对位硬限） */
/* 默认值必须落在 valid_config 的合法区间内，否则新机保存标定会被整体拒绝。 */
#define VISION_ALIGN_MIN_SPS 700.0f
#define VISION_ALIGN_DEFAULT_SPS VISION_ALIGN_MIN_SPS
/* 升降速度最低可调到 100 步/秒，6000 步单程就要 60s；给整个取放动作留足余量。 */
#define COMPETITION_ACTION_TIMEOUT_MS 180000
/* 第三趟放完后倒退回车发区：3 个物料间距 + 70mm */
#define COMPETITION_RETURN_EXTRA_MM 70.0f
/* 越过上面的停车点后继续倒退找第一条横线的最大额外距离；找到后原地再退 90mm */
#define COMPETITION_RETURN_SEARCH_MM 500.0f
#define COMPETITION_RETURN_BACKOFF_MM 90.0f
/* 抓取确认后 K230 全屏亮物料颜色的时长 */
#define COMPETITION_COLOR_FLASH_MS 3000
/* 取/放回零后的脱离动作（摄像头 90° 安装）：
   视野下 = 底盘左（dx=-70），视野左 = 底盘前（dy=+70）。 */
#define COMPETITION_POST_ACTION_LEFT_MM     70.0f
#define COMPETITION_POST_ACTION_FORWARD_MM  70.0f
/* 70/70 脱离后先盲走 2 秒，再切回循迹 */
#define COMPETITION_BLIND_FORWARD_MS 2000
#define COMPETITION_BRAKE_TIMEOUT_MS 1800
#define COMPETITION_BRAKE_MARGIN_MS 800
#define COMPETITION_SENSOR_TIMEOUT_MS 500
#define COMPETITION_LINE_LOST_TIMEOUT_MS 3000
/* 盲走单段最短等待；实际超时按距离/配置速度动态放宽（见 blind_timeout_ms）。 */
#define COMPETITION_BLIND_TIMEOUT_MS 25000
/* 物料盘视觉分度：最长搜索时间与每次小脉冲后的等待 */
#define COMPETITION_TRAY_VISION_TIMEOUT_MS 15000
#define COMPETITION_TRAY_VISION_SETTLE_MS 250
/* 1 = 比赛全自动（检测到站点直接进入识别/对位/抓放）；
   0 = 调试用“逢站点停车，等待网页执行/跳过”。 */
#define COMPETITION_AUTO_MODE 1

/* 调试暂停恢复：向前定步跨出横线的距离（微步）与峰值速度。
   1500 微步 ≈ 96mm，足够让 8 路探头离开常见 20~30mm 的站点线。 */
#define DEBUG_RESUME_CROSS_STEPS 1500
#define DEBUG_RESUME_CROSS_SPEED 2400.0f

/* 站点类型：用于决定“执行”按钮走抓取还是放置脚本 */
#define DEBUG_STATION_NONE   0
#define DEBUG_STATION_SOURCE 1
#define DEBUG_STATION_TARGET 2

/* 机械臂/夹爪默认标定与 Z 限位边界：default_config、valid_config、
   competition_reset_* 与 competition_set_z_limits 共用同一组数值。 */
#define DEFAULT_Z_TRANSPORT_STEPS        0
#define DEFAULT_Z_GROUND_PICK_STEPS   6000
#define DEFAULT_Z_TRAY_STEPS          2500
#define DEFAULT_Z_GROUND_PLACE_STEPS  6000
#define DEFAULT_Z_MIN_STEPS         (-10000)
#define DEFAULT_Z_MAX_STEPS           10000
#define DEFAULT_GRIPPER_OPEN_DEG       120
#define DEFAULT_GRIPPER_CLOSED_DEG      60
#define DEFAULT_GRIPPER_MIN_DEG          0
#define Z_LIMIT_BOUND_STEPS         100000
#define Z_MIN_TRAVEL_STEPS             100

static SemaphoreHandle_t s_lock;
static competition_config_t s_config;
static competition_state_t s_state = COMPETITION_MANUAL;
static competition_error_t s_error = COMPETITION_ERROR_NONE;
static bool s_state_entry;
static bool s_running;
/* 就地连续抓取目标数：0 = 正常比赛流程（收臂后循迹）；
   1 = 单趟抓 1 个（第二趟）；2 = 第一趟抓 2 个。
   非 0 时不做循迹，直接 PREP→视觉→抓放。 */
static uint8_t s_batch_picks;
/* 一键摆放：按托盘颜色台账自动得到本次要放的物料数，以及按角度升序的槽位顺序 */
static uint8_t s_batch_places;
static uint8_t s_place_order[TRAY_SLOT_COUNT];
static uint8_t s_place_order_count;
static bool s_place_mode;   /* 当前自动流程是“一键摆放”，用于对齐后进 PLACE_ONE */
static bool s_config_confirmed;
static bool s_z_zero_valid;
static uint8_t s_picked_count;
static uint8_t s_placed_count;
static uint8_t s_current_tray_slot;   /* 固定物料盘当前槽位 0~2 */
static uint8_t s_align_iterations;
static int64_t s_align_last_seen_ms; /* 视觉对位：最近一次有效目标的本地时间 */
static int64_t s_prep_settle_ms;   /* SOURCE_PREP：动作到位后的稳定计时起点 */
static bool s_prep_base_started;   /* SOURCE_PREP：Z 到位后才开始转底座 */
static vision_color_t s_current_color;
static vision_color_t s_required_color;
static station_detector_t s_station;
static int64_t s_state_started_ms;
static int64_t s_run_started_ms;
static int64_t s_vision_after_ms;
/* SOURCE_IDENTIFY 四向微扫：进度计时、步序号、停稳/触发计时 */
static int64_t s_identify_progress_ms;
static int64_t s_search_settle_ms;
static int64_t s_search_wait_ms;   /* 进入识别后至少等待 300ms 再搜索 */
static uint8_t s_search_step;      /* 0..7 已执行步数；8 = 全部走完 */
static bool s_search_moving;
static bool s_search_hint_move;    /* 当前移动来自瞬时检测提示，而非十字步 */
static int64_t s_search_move_seen_ms; /* 起步时已消费的视觉帧时间戳 */
static int64_t s_search_deadline_ms;  /* 搜索总时限，0 = 尚未开始搜索 */
static bool s_blind_arrived;       /* 本次识别是否由 BLIND_MOVE 到达 */
/* 最近一次瞬时检测：方向提示 */
static int64_t s_vision_hint_ms;
static int64_t s_hint_last_result_ms;
static int16_t s_hint_dx;
static int16_t s_hint_dy;
static uint32_t s_sensor_seq;
static int64_t s_sensor_changed_ms;
static int64_t s_line_seen_ms;

/* 盲走：离开黑线去物料/靶环，或抓完 3 个后回到黑线。
   支持两段式：先横向 dx（右为正），再纵向 dy（前为正）。 */
static float s_blind_dx_mm;
static float s_blind_dy_mm;
static uint8_t s_blind_phase;   /* 0 = 先走 dx；1 = 再走 dy */
static competition_state_t s_blind_next_state = COMPETITION_MANUAL;
/* 回线后忽略横线的下一状态：取料后去靶区，放料后回源站 */
static competition_state_t s_ignore_next_state = COMPETITION_SOURCE_TRAVEL;
/* 70/70 脱离后的 2 秒盲走结束时要进入的循迹方向（源/靶） */
static competition_state_t s_forward_next_state = COMPETITION_TARGET_TRAVEL;
/* 第三趟倒车回发车区：0 = 继续倒退找横线；1 = 已见横线，等车轮停稳后原地退 90mm */
static uint8_t s_home_phase;

/* 半自动调试抓取：无锁标志供 Web 手动命令查询，暂停计时不计入 6 分钟总时限 */
static volatile bool s_debug_mode = (COMPETITION_AUTO_MODE == 0);
static volatile bool s_debug_paused;
static bool s_resume_pending;
static bool s_resume_crossing;
static uint8_t s_pause_kind;
static competition_state_t s_paused_from = COMPETITION_SOURCE_TRAVEL;
static int64_t s_pause_started_ms;
/* true = competition_start() 的三趟完整比赛；false = 一键抓取/摆放 */
static bool s_lap_mode;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void default_config(competition_config_t *config)
{
    *config = (competition_config_t) {
        .manipulator = {
            .z_transport = DEFAULT_Z_TRANSPORT_STEPS,
            /* Z 位置按微步计：整步标定值 × 细分倍数 */
            .z_ground_pick = DEFAULT_Z_GROUND_PICK_STEPS * LIFT_MICROSTEP,
            .z_tray = DEFAULT_Z_TRAY_STEPS * LIFT_MICROSTEP,
            .z_ground_place = DEFAULT_Z_GROUND_PLACE_STEPS * LIFT_MICROSTEP,
            .z_min = DEFAULT_Z_MIN_STEPS * LIFT_MICROSTEP,
            .z_max = DEFAULT_Z_MAX_STEPS * LIFT_MICROSTEP,
            .base_stow = 90,
            .base_pick = 0,
            .base_tray = 180,
            .base_place = 0,
            /* 固定物料盘：3 个槽位对应的底座角度 */
            .tray_angles = {96, 140, 180},
            /* 180° 位置舵机：张开/夹紧为绝对角度。
               实测速度角 60 对应夹紧方向、120 对应张开方向，故默认 120/60；
               若实物方向仍相反，把 gopen 与 gclose 对调即可。 */
            .gripper_open = DEFAULT_GRIPPER_OPEN_DEG,
            .gripper_closed = DEFAULT_GRIPPER_CLOSED_DEG,
            .gripper_min_deg = DEFAULT_GRIPPER_MIN_DEG,
            .base_settle_ms = 700,
            .gripper_settle_ms = 300,
            .lift_speed_sps = LIFT_SPEED_DEFAULT,
        },
        .material_target_cx = 320,   /* DNK230D 摄像头为 VGA 640x480 */
        .material_target_cy = 240,
        .ring_target_cx = 320,
        .ring_target_cy = 240,
        .vision_tolerance_px = 8,
        .vision_min_confidence = 10,
        .max_align_iterations = 5,
        .vision_x_sign = 1,
        .vision_y_sign = 1,
        .align_nudge_mm = 25.0f,   /* 单次对位最大位移 mm */
        .align_speed_sps = VISION_ALIGN_DEFAULT_SPS, /* 视觉对位速度上限 */
        .tray_speed_angle = TRAY_DEFAULT_SPEED_ANGLE, /* 越接近 90 越慢 */
        .tray_index_ms = TRAY_DEFAULT_INDEX_MS,       /* 3 槽，每格 120° */
        .tray_soft_ms = TRAY_DEFAULT_SOFT_MS,         /* 柔启动/柔停止 */
        .tray_vision_speed = 86,     /* 视觉对中固定 86 正转 / 94 反转 */
        .tray_vision_ms60 = 900,     /* 实测 86/94 转 900ms ≈ 60° */
        .tray_vision_step_ms = 150,  /* 单次修正脉冲，约 10° */
        .source_enter_mm = 150,      /* 横线 → 第一个物料 */
        .source_step_mm = 150,       /* 物料间距 */
        .source_exit_mm = -450,      /* 抓完 3 个回黑线（通常 ≈ -(enter+2*step)） */
        .target_enter_mm = 150,      /* 横线 → 第一个靶环 */
        .target_step_mm = 150,       /* 靶环间距 */
        .tray_vision_enable = 1,     /* 用 K230 黑胶带闭环分度 */
        .tray_target_cx = 320,
        .tray_target_cy = 160,       /* 理想槽位在画面上方 1/3（640x480） */
        .tray_tolerance_px = 12,
        .tray_step_ms = 120,
        .tray_max_steps = 40,
        .tray_dir_sign = 1,
        .source_side_mm = 0,        /* 巡线后先向右；0 = 回退旧 source_enter_mm */
        .source_forward_steps = 0,  /* 旧字段：迁移用，新代码不再使用 */
        .station_ignore_mm = COMPETITION_STATION_IGNORE_MM_DEFAULT,
        .source_forward_mm = 0,     /* 向右后前进 mm；0 = 回退旧值 */
    };
    station_detector_t detector;
    station_detector_init(&detector);
    config->station = detector.config;
}

static bool valid_config(const competition_config_t *config)
{
    const manipulator_config_t *m = &config->manipulator;
    /* 运输高度与各动作高度都以“当前 Z 坐标”表示，统一受软限位约束；
       零点由 z_zero 在运输位建立，因此运输高度也允许标定成非 0。 */
    if (m->z_min < -(Z_LIMIT_BOUND_STEPS * LIFT_MICROSTEP) ||
        m->z_min >= m->z_max ||
        /* 零点是人为选定的坐标原点：可以把最高点定成 0（动作都在负半轴），
           但必须保留至少 100 整步的行程。 */
        (int64_t)m->z_max - m->z_min < Z_MIN_TRAVEL_STEPS * LIFT_MICROSTEP ||
        m->z_max > Z_LIMIT_BOUND_STEPS * LIFT_MICROSTEP ||
        m->z_transport < m->z_min || m->z_transport > m->z_max ||
        m->z_ground_pick < m->z_min || m->z_ground_pick > m->z_max ||
        m->z_tray < m->z_min || m->z_tray > m->z_max ||
        m->z_ground_place < m->z_min || m->z_ground_place > m->z_max ||
        m->base_stow > 180 || m->base_pick > 180 || m->base_tray > 180 ||
        m->base_place > 180 ||
        m->tray_angles[0] > 180 || m->tray_angles[1] > 180 ||
        m->tray_angles[2] > 180 ||
        m->gripper_open > 180 || m->gripper_closed > 180 ||
        m->gripper_min_deg >= 180 ||
        m->gripper_open == m->gripper_closed || m->base_settle_ms > 5000 ||
        m->gripper_settle_ms > 5000 || !isfinite(m->lift_speed_sps) ||
        m->lift_speed_sps < LIFT_SPEED_MIN || m->lift_speed_sps > LIFT_SPEED_MAX) {
        return false;
    }
    /* K230D 使用 VGA 640x480，目标点范围随之放大 */
    if (config->material_target_cx >= 640 || config->ring_target_cx >= 640 ||
        config->material_target_cy >= 480 || config->ring_target_cy >= 480 ||
        config->vision_tolerance_px == 0 || config->vision_tolerance_px > 100 ||
        config->vision_min_confidence > 100 || config->max_align_iterations == 0 ||
        config->max_align_iterations > 20 ||
        (config->vision_x_sign != 1 && config->vision_x_sign != -1) ||
        (config->vision_y_sign != 1 && config->vision_y_sign != -1) ||
        !isfinite(config->align_nudge_mm) || !isfinite(config->align_speed_sps) ||
        /* 1 步 ≈ 1.02mm；小于 1mm 的微调会被四舍五入成 0 步并直接判失败 */
        config->align_nudge_mm < 1.0f || config->align_nudge_mm > 50.0f ||
        config->align_speed_sps < VISION_ALIGN_MIN_SPS ||
        config->align_speed_sps > STEPPER_MAX_SPEED ||
        config->tray_speed_angle < TRAY_SPEED_ANGLE_MIN ||
        config->tray_speed_angle > TRAY_SPEED_ANGLE_MAX ||
        config->tray_index_ms < TRAY_INDEX_MS_MIN ||
        config->tray_index_ms > TRAY_INDEX_MS_MAX ||
        config->tray_soft_ms > TRAY_SOFT_MS_MAX) {
        return false;
    }
    /* 盲走距离：±5m 内；物料/靶环间距必须非零，否则会在原地重复抓取 */
    if (config->source_enter_mm < -5000 || config->source_enter_mm > 5000 ||
        config->source_exit_mm < -5000 || config->source_exit_mm > 5000 ||
        config->target_enter_mm < -5000 || config->target_enter_mm > 5000 ||
        config->source_step_mm == 0 || config->source_step_mm < -5000 ||
        config->source_step_mm > 5000 ||
        config->target_step_mm == 0 || config->target_step_mm < -5000 ||
        config->target_step_mm > 5000 ||
        config->source_side_mm < -5000 || config->source_side_mm > 5000 ||
        config->source_forward_steps < -200000 ||
        config->source_forward_steps > 200000 ||
        config->source_forward_mm < -5000 || config->source_forward_mm > 5000 ||
        config->station_ignore_mm < 0 || config->station_ignore_mm > 5000) {
        return false;
    }
    if (config->tray_vision_enable) {
        if (config->tray_target_cx >= 640 || config->tray_target_cy >= 480 ||
            config->tray_tolerance_px < 2 || config->tray_tolerance_px > 100 ||
            config->tray_step_ms < 30 || config->tray_step_ms > 500 ||
            config->tray_max_steps < 1 || config->tray_max_steps > 100 ||
            (config->tray_dir_sign != 1 && config->tray_dir_sign != -1)) {
            return false;
        }
    }
    if (config->tray_vision_speed < 60 || config->tray_vision_speed >= 90 ||
        config->tray_vision_ms60 < 100 || config->tray_vision_ms60 > 5000 ||
        config->tray_vision_step_ms < 20 || config->tray_vision_step_ms > 2000) {
        return false;
    }
    const station_detector_config_t *station = &config->station;
    return station->min_black >= 2 && station->min_black <= 8 &&
           station->confirm_frames >= 1 && station->confirm_frames <= 10 &&
           station->clear_max_black < station->min_black &&
           station->rearm_frames >= 1 && station->rearm_frames <= 20 &&
           station->min_interval_ms <= 10000;
}

static void apply_config(void)
{
    manipulator_configure(&s_config.manipulator);
    s_station.config = s_config.station;
    /* 纯循迹模式也使用同一套横线参数，检测到横线自动停车 */
    chassis_set_station_config(&s_config.station);
    /* 标定值直接变成升降软限位：开环升降没有反馈，越界只能靠这里挡住。 */
    /* 上下限按标定值安装；默认 z_min 为负，保证上电后可以先向下点动 */
    chassis_set_lift_limits(s_config.manipulator.z_min, s_config.manipulator.z_max);
    /* 把网页的准星位置/区域同步给 K230；K230 掉线时缓存，心跳会重发 */
    k230_link_set_target(s_config.material_target_cx,
                         s_config.material_target_cy,
                         s_config.vision_tolerance_px);
}

static void change_state(competition_state_t state)
{
    int64_t now = now_ms();
    if (s_state == COMPETITION_DEBUG_PAUSE && state != COMPETITION_DEBUG_PAUSE) {
        /* 人工抓取所花时间不计入比赛总时限 */
        if (s_run_started_ms > 0 && s_pause_started_ms > 0) {
            s_run_started_ms += now - s_pause_started_ms;
        }
        s_debug_paused = false;
        s_resume_pending = false;
        s_resume_crossing = false;
        s_pause_kind = DEBUG_STATION_NONE;
    }
    if (state == COMPETITION_DEBUG_PAUSE) {
        s_pause_started_ms = now;
        s_debug_paused = true;
    }
    s_state = state;
    s_state_started_ms = now;
    s_state_entry = true;
}

static void abort_locked(competition_error_t error)
{
    s_running = false;
    s_lap_mode = false;
    s_place_mode = false;
    s_blind_arrived = false;
    s_search_moving = false;
    s_search_hint_move = false;
    s_vision_hint_ms = 0;
    s_error = error;
    s_state = COMPETITION_ABORTED;
    s_state_entry = false;
    s_debug_paused = false;
    s_resume_pending = false;
    s_resume_crossing = false;
    s_pause_kind = DEBUG_STATION_NONE;
    s_z_zero_valid = false;
    s_forward_next_state = COMPETITION_TARGET_TRAVEL;
    s_home_phase = 0;
    manipulator_abort();
    chassis_stop();
    chassis_set_line_station_enabled(true);
    tray_controller_abort();
    lu9685_pulse_stop_all();
    k230_link_set_mode(VISION_MODE_IDLE);
}

static void finish_locked(void)
{
    s_running = false;
    s_lap_mode = false;
    s_place_mode = false;
    s_blind_arrived = false;
    s_search_moving = false;
    s_search_hint_move = false;
    s_vision_hint_ms = 0;
    s_error = COMPETITION_ERROR_NONE;
    s_state = COMPETITION_FINISHED;
    s_state_entry = false;
    s_debug_paused = false;
    s_resume_pending = false;
    s_resume_crossing = false;
    s_pause_kind = DEBUG_STATION_NONE;
    s_forward_next_state = COMPETITION_TARGET_TRAVEL;
    s_home_phase = 0;
    chassis_stop();
    chassis_set_line_station_enabled(true);
    lu9685_pulse_stop_all();
    k230_link_set_mode(VISION_MODE_IDLE);
}

/* dx_mm：+右 / -左；dy_mm：+前 / -后；先走 dx，再走 dy */
static void start_blind_move_xy(float dx_mm, float dy_mm, competition_state_t next)
{
    s_blind_next_state = next;
    s_blind_dx_mm = dx_mm;
    s_blind_dy_mm = dy_mm;
    if (fabsf(dx_mm) < 0.01f && fabsf(dy_mm) < 0.01f) {
        change_state(next);
        return;
    }
    s_blind_phase = (fabsf(dx_mm) >= 0.01f) ? 0 : 1;
    change_state(COMPETITION_BLIND_MOVE);
}

static void start_blind_move(int32_t mm, competition_state_t next)
{
    start_blind_move_xy(0.0f, (float)mm, next);
}

/* 第 lap 趟（0 基）从源站横线到物料的盲走量。
   三趟完整比赛复用 enter + lap×step：
   - 新标定（sside/sfwd 非 0）：横向保持不变，纵向在 sfwd 基础上每趟加 step；
   - 旧标定：纯前进 source_enter_mm + lap×source_step_mm。 */
static void source_entry_delta(int lap, float *dx_mm, float *dy_mm)
{
    if (s_config.source_side_mm != 0 || s_config.source_forward_mm != 0) {
        *dx_mm = (float)s_config.source_side_mm;
        *dy_mm = (float)s_config.source_forward_mm +
                 (float)lap * (float)s_config.source_step_mm;
    } else {
        *dx_mm = 0.0f;
        *dy_mm = (float)s_config.source_enter_mm +
                 (float)lap * (float)s_config.source_step_mm;
    }
}

/* 第 lap 趟从靶站横线到圆环的盲走量（mm，正=前进）。 */
static float target_entry_mm(int lap)
{
    return (float)s_config.target_enter_mm +
           (float)lap * (float)s_config.target_step_mm;
}

/* 按本段距离与当前盲走速度计算超时（至少 COMPETITION_BLIND_TIMEOUT_MS）。
   盲走速度取 align_speed_sps；标定距离变大时不会误判 CHASSIS 超时。 */
static uint32_t blind_timeout_ms(void)
{
    float dist_mm = fabsf(s_blind_dx_mm) + fabsf(s_blind_dy_mm);
    float mm_per_s =
        mecanum_steps_to_mps((int32_t)s_config.align_speed_sps) * 1000.0f;
    if (mm_per_s < 10.0f) {
        mm_per_s = 10.0f;
    }
    uint32_t ms = (uint32_t)(dist_mm / mm_per_s * 2000.0f) + 3000U;
    return (ms > COMPETITION_BLIND_TIMEOUT_MS) ? ms : COMPETITION_BLIND_TIMEOUT_MS;
}

static void update_blind_move(void)
{
    if (now_ms() - s_state_started_ms > blind_timeout_ms()) {
        abort_locked(COMPETITION_ERROR_CHASSIS);
        return;
    }
    if (chassis_translation_active()) {
        return;
    }
    if (!chassis_translation_done()) {
        abort_locked(COMPETITION_ERROR_CHASSIS);
        return;
    }
    chassis_stop();
    if (s_blind_phase == 0 && fabsf(s_blind_dy_mm) >= 0.01f) {
        /* 横向到位，开始第二段纵向 */
        s_blind_phase = 1;
        change_state(COMPETITION_BLIND_MOVE);
        return;
    }
    /* 记录“本站在定步盲走之后”：只有这种到站才启用四向微扫 */
    s_blind_arrived = true;
    change_state(s_blind_next_state);
}

/* 70/70 之后的 2 秒直行盲走：时间到就停车并进入 TRAVEL 循迹 */
static void update_blind_forward(void)
{
    if (now_ms() - s_state_started_ms >= COMPETITION_BLIND_FORWARD_MS ||
        !chassis_translation_active()) {
        chassis_stop();
        change_state(s_forward_next_state);
    }
}

static bool enter_state(void)
{
    s_state_entry = false;
    esp_err_t err = ESP_OK;
    switch (s_state) {
        case COMPETITION_ARM_STOW:
            if (k230_link_set_mode(VISION_MODE_IDLE) != ESP_OK) {
                abort_locked(COMPETITION_ERROR_VISION_LINK);
                return false;
            }
            err = manipulator_start(MANIPULATOR_OP_STOW);
            break;
        case COMPETITION_SOURCE_TRAVEL:
        case COMPETITION_TARGET_TRAVEL:
            if (k230_link_set_mode(VISION_MODE_IDLE) != ESP_OK) {
                abort_locked(COMPETITION_ERROR_VISION_LINK);
                return false;
            }
            s_station.config = s_config.station;
            station_detector_reset(&s_station, now_ms());
            s_sensor_seq = ads1115_get_seq();
            s_sensor_changed_ms = now_ms();
            s_line_seen_ms = now_ms();
            /* 比赛由自己的站点状态机停车，关闭纯循迹的自动停车，
               避免它在回零后的横线上先把车停成 MANUAL、流程卡在 TRAVEL。 */
            chassis_set_line_station_enabled(false);
            chassis_set_mode(CHASSIS_MODE_LINE);
            break;
        case COMPETITION_SOURCE_PREP:
            /* 到站先把底座转到赛道取料位（base_pick），Z 保持运输位；
               等底座缓动和升降都停稳后再开视觉，避免用旧画面/晃动画面。 */
            if (k230_link_set_mode(VISION_MODE_IDLE) != ESP_OK) {
                abort_locked(COMPETITION_ERROR_VISION_LINK);
                return false;
            }
            err = chassis_lift_move_to(s_config.manipulator.z_transport,
                                       s_config.manipulator.lift_speed_sps);
            if (err != ESP_OK) {
                abort_locked(COMPETITION_ERROR_MANIPULATOR);
                return false;
            }
            /* 先升到工位上，等升降停稳后再转底座，避免低位旋转碰撞 */
            s_prep_base_started = false;
            s_prep_settle_ms = 0;
            break;
        case COMPETITION_SOURCE_IDENTIFY:
        case COMPETITION_TARGET_IDENTIFY:
            s_vision_after_ms = now_ms();
            s_identify_progress_ms = s_vision_after_ms;
            s_search_step = 0;
            s_search_settle_ms = 0;
            s_search_moving = false;
            s_search_hint_move = false;
            s_search_move_seen_ms = 0;
            s_search_deadline_ms = 0;
            s_search_wait_ms = s_vision_after_ms + COMPETITION_SEARCH_TRIGGER_MS;
            s_vision_hint_ms = 0;
            s_hint_last_result_ms = 0;
            s_hint_dx = 0;
            s_hint_dy = 0;
            if (s_state == COMPETITION_SOURCE_IDENTIFY) {
                /* 物料对位用物料准星 */
                k230_link_set_target(s_config.material_target_cx,
                                     s_config.material_target_cy,
                                     s_config.vision_tolerance_px);
                if (k230_link_set_mode(VISION_MODE_MATERIAL) != ESP_OK) {
                    abort_locked(COMPETITION_ERROR_VISION_LINK);
                    return false;
                }
            } else {
                /* 圆环对位用圆环准星（rcx/rcy） */
                k230_link_set_target(s_config.ring_target_cx,
                                     s_config.ring_target_cy,
                                     s_config.vision_tolerance_px);
                if (k230_link_set_mode(VISION_MODE_RING) != ESP_OK) {
                    abort_locked(COMPETITION_ERROR_VISION_LINK);
                    return false;
                }
            }
            break;
        case COMPETITION_SOURCE_ALIGN:
        case COMPETITION_TARGET_ALIGN:
            s_align_iterations = 0;
            s_align_last_seen_ms = 0;
            s_vision_after_ms = now_ms();
            /* 对位用和手动遥控相同的速度控制，先切回 MANUAL 并停车 */
            chassis_stop();
            break;
        case COMPETITION_SOURCE_PICK_LOAD: {
            if (s_lap_mode) {
                /* 三趟：每趟只装 1 件，放完即清空，固定用 0 号槽 */
                s_current_tray_slot = 0;
            } else {
                /* 固定物料盘装盘顺序：
                   - 两件抓/完整流程：先从最里侧放起，避免旋转时碰到已放物料
                     两件抓：第 1 个 → tray_angles[2]（180°）、第 2 个 → [1]；
                     完整流程：第 3 个 → [0]（≈102°）；
                   - 单次抓取仍落 tray_angles[0]（1 号槽，留给第二趟）。 */
                uint8_t idx = s_picked_count < TRAY_SLOT_COUNT
                                  ? s_picked_count : (TRAY_SLOT_COUNT - 1);
                if (s_batch_picks == 1) {
                    s_current_tray_slot = idx;
                } else {
                    s_current_tray_slot = (uint8_t)(TRAY_SLOT_COUNT - 1 - idx);
                }
            }
            manipulator_set_tray_slot(s_current_tray_slot);
            err = manipulator_start(MANIPULATOR_OP_PICK_AND_LOAD);
            if (err == ESP_OK && s_current_color != VISION_COLOR_UNKNOWN) {
                /* 抓取动作已确认启动：让 K230 全屏亮该物料颜色 3 秒 */
                (void)k230_link_flash_color(s_current_color,
                                            COMPETITION_COLOR_FLASH_MS);
            }
            break;
        }
        case COMPETITION_BLIND_MOVE:
            if (!stepper_chassis_enabled()) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return false;
            }
            {
                float dx = (s_blind_phase == 0) ? s_blind_dx_mm : 0.0f;
                float dy = (s_blind_phase == 1) ? s_blind_dy_mm : 0.0f;
                if (chassis_start_translation(dx, dy,
                                              s_config.align_speed_sps) != ESP_OK) {
                    abort_locked(COMPETITION_ERROR_CHASSIS);
                    return false;
                }
            }
            break;
        case COMPETITION_BLIND_FORWARD: {
            /* 70/70 已把车送到线附近：先按正常底盘速度盲走 2 秒，
               把本区域的第 2/3 条横线全部甩到身后，再切回循迹。
               距离只用于兜底，实际以时间到点为准。 */
            if (!stepper_chassis_enabled()) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return false;
            }
            float base_sps = 0.0f, lift_sps = 0.0f;
            chassis_get_speeds(&base_sps, &lift_sps);
            if (base_sps < 200.0f) {
                base_sps = 200.0f;
            }
            float mm_per_s = mecanum_steps_to_mps((int32_t)lroundf(base_sps)) * 1000.0f;
            float distance = mm_per_s * (COMPETITION_BLIND_FORWARD_MS / 1000.0f) + 100.0f;
            if (distance < 100.0f) {
                distance = 100.0f;
            }
            if (chassis_start_translation(0.0f, distance, base_sps) != ESP_OK) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return false;
            }
            break;
        }
        case COMPETITION_RETURN_HOME:
            /* 已越过原停车点：继续倒退，边走边找第一条横线。
               这段只倒车，不会进入抓取/摆放状态；找到后停车并原地再退 90mm。 */
            if (!stepper_chassis_enabled()) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return false;
            }
            s_station.config = s_config.station;
            station_detector_reset(&s_station, now_ms());
            s_sensor_seq = ads1115_get_seq();
            s_sensor_changed_ms = now_ms();
            s_home_phase = 0;
            s_blind_dx_mm = 0.0f;
            s_blind_dy_mm = -COMPETITION_RETURN_SEARCH_MM;
            if (chassis_start_translation(0.0f, -COMPETITION_RETURN_SEARCH_MM,
                                          s_config.align_speed_sps) != ESP_OK) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return false;
            }
            break;
        case COMPETITION_IGNORE_LINES:
            /* 回线后直行忽略同区域第 2/3 条横线；位置模式不会触发站点检测 */
            if (!stepper_chassis_enabled()) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return false;
            }
            if (s_config.station_ignore_mm <= 0 ||
                chassis_start_translation(0.0f, (float)s_config.station_ignore_mm,
                                          s_config.align_speed_sps) != ESP_OK) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return false;
            }
            s_blind_dx_mm = 0.0f;
            s_blind_dy_mm = (float)s_config.station_ignore_mm;
            break;
        case COMPETITION_TARGET_SELECT: {
            if (s_lap_mode) {
                /* 三趟：本趟取料时就已知装在 0 号槽，不能按“圆环颜色”去找 */
                tray_status_t tray;
                tray_controller_get_status(&tray);
                if (tray.colors[s_current_tray_slot] == VISION_COLOR_UNKNOWN) {
                    abort_locked(COMPETITION_ERROR_TRAY);
                    return false;
                }
                manipulator_set_tray_slot(s_current_tray_slot);
                break;
            }
            int slot = tray_controller_find_color(s_required_color);
            if (slot < 0) {
                abort_locked(COMPETITION_ERROR_TRAY);
                return false;
            }
            /* 不再转物料盘：记录槽位，下一拍进入取料放置 */
            manipulator_set_tray_slot((uint8_t)slot);
            s_current_tray_slot = (uint8_t)slot;
            break;
        }
        case COMPETITION_TARGET_PLACE:
            /* UNLOAD_AND_PLACE 本身就是“取盘料→放到地面→收臂 90°”，
               靶区高度用独立标定的 z_ground_place，三趟/旧流程共用。 */
            err = manipulator_start(MANIPULATOR_OP_UNLOAD_AND_PLACE);
            break;
        case COMPETITION_PLACE_READY:
            /* 摆放不依赖视觉；顺手把 K230 切回 IDLE（离线也不影响） */
            (void)k230_link_set_mode(VISION_MODE_IDLE);
            /* 夹爪张开 → Z 工位上 → 底座 0° */
            err = manipulator_start(MANIPULATOR_OP_PLACE_READY);
            break;
        case COMPETITION_PLACE_ONE:
            /* 人工已定位：先停住底盘，再按“角度小优先”的槽位取料摆放 */
            chassis_stop();
            if (s_placed_count >= s_place_order_count) {
                abort_locked(COMPETITION_ERROR_TRAY);
                return false;
            }
            s_current_tray_slot = s_place_order[s_placed_count];
            manipulator_set_tray_slot(s_current_tray_slot);
            err = manipulator_start(MANIPULATOR_OP_PLACE_ONE);
            break;
        case COMPETITION_PLACE_STOW:
            /* 放完最后一件：打开夹爪 → Z 工位上 → 底座回 90° */
            err = manipulator_start(MANIPULATOR_OP_STOW);
            break;
        default:
            break;
    }
    if (err != ESP_OK) {
        abort_locked(COMPETITION_ERROR_MANIPULATOR);
        return false;
    }
    return true;
}

static void update_travel(bool source)
{
    float volts[LINE_SENSOR_COUNT] = { 0 };
    uint32_t seq = 0;
    if (!ads1115_get_latest(volts, &seq)) {
        if (now_ms() - s_sensor_changed_ms > COMPETITION_SENSOR_TIMEOUT_MS) {
            abort_locked(COMPETITION_ERROR_SENSOR);
        }
        return;
    }
    if (seq != s_sensor_seq) {
        s_sensor_seq = seq;
        s_sensor_changed_ms = now_ms();
    } else if (now_ms() - s_sensor_changed_ms > COMPETITION_SENSOR_TIMEOUT_MS) {
        abort_locked(COMPETITION_ERROR_SENSOR);
        return;
    }

    /* 全自动比赛没有人盯车：丢线 3s 必须停车中止，不能保持基础速度盲走。 */
    chassis_status_t chassis_st;
    chassis_get_status(&chassis_st);
    if (chassis_st.line_seen) {
        s_line_seen_ms = now_ms();
    } else if (now_ms() - s_line_seen_ms > COMPETITION_LINE_LOST_TIMEOUT_MS) {
        abort_locked(COMPETITION_ERROR_SENSOR);
        return;
    }

    uint8_t mask = line_follow_black_mask(volts);
    if (station_detector_update(&s_station, mask, seq, now_ms())) {
        chassis_stop();
        if (!s_debug_mode) {
            /* 比赛模式：停车后自动盲走 → 识别 → 对位 → 抓/放 */
            change_state(source ? COMPETITION_SOURCE_BRAKE : COMPETITION_TARGET_BRAKE);
        } else {
            /* 调试模式：逢横线即停，交给 Web 人工遥控/视觉标定/执行 */
            s_paused_from = source ? COMPETITION_SOURCE_TRAVEL
                                   : COMPETITION_TARGET_TRAVEL;
            s_pause_kind = source ? DEBUG_STATION_SOURCE : DEBUG_STATION_TARGET;
            change_state(COMPETITION_DEBUG_PAUSE);
        }
    }
}

static bool wheels_stopped(void)
{
    for (int i = 0; i < 4; ++i) {
        if (fabsf(stepper_get_speed((stepper_axis_t)i)) > 1.0f) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 第三趟回发车区：越过原停车点后继续倒退找第一条横线
 *
 * 第一阶段只倒退、不判横线：走过 3×物料间距 + 70mm 的停车点后继续倒车，
 * 同时用 8 路探头找第一条横贯探头的横线。看到横线立即停车，等轮子停稳
 * 后再原地后退 90mm，然后进入 FINISHED 停车。这里不进入任何抓取状态，
 * 因此不会触发物料抓取。
 */
static void update_return_home(void)
{
    int64_t now = now_ms();
    if (now - s_state_started_ms > blind_timeout_ms()) {
        abort_locked(COMPETITION_ERROR_CHASSIS);
        return;
    }

    if (s_home_phase == 0) {
        float volts[LINE_SENSOR_COUNT] = { 0 };
        uint32_t seq = 0;
        if (ads1115_get_latest(volts, &seq)) {
            if (seq != s_sensor_seq) {
                s_sensor_seq = seq;
                s_sensor_changed_ms = now;
                uint8_t mask = line_follow_black_mask(volts);
                if (station_detector_update(&s_station, mask, seq, now)) {
                    /* 越过停车点后的第一条横线：只停车，不抓料 */
                    chassis_stop();
                    s_home_phase = 1;
                    return;
                }
            } else if (now - s_sensor_changed_ms > COMPETITION_SENSOR_TIMEOUT_MS) {
                abort_locked(COMPETITION_ERROR_SENSOR);
                return;
            }
        }
        if (!chassis_translation_active()) {
            if (!chassis_translation_done()) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
                return;
            }
            /* 搜索距离内没有横线：停在原地结束，避免继续倒退撞车 */
            chassis_stop();
            finish_locked();
        }
        return;
    }

    /* 已见横线：等轮子停稳后原地后退 90mm；BLIND_MOVE 完成后进 FINISHED 停车 */
    if (wheels_stopped()) {
        start_blind_move((int32_t)lroundf(-COMPETITION_RETURN_BACKOFF_MM),
                         COMPETITION_FINISHED);
    }
}

/**
 * @brief 调试暂停处理
 *
 * 暂停期间不做任何自动动作，Web 可手动控制底盘/升降/舵机。
 * 收到恢复请求后：等轮子停稳 → 定步前移跨线 → 回到暂停前的循迹状态。
 * 全程只在 10ms 节拍内短暂持锁，不阻塞 HTTP 手动命令。
 */
static void update_debug_pause(void)
{
    if (!s_resume_pending) {
        return;
    }

    if (s_resume_crossing) {
        if (chassis_translation_active()) {
            return;
        }
        if (!chassis_translation_done()) {
            abort_locked(COMPETITION_ERROR_CHASSIS);
            return;
        }
        /* change_state() 进入循迹状态时会重置站点检测并重新武装 */
        change_state(s_paused_from);
        return;
    }

    if (!stepper_chassis_enabled()) {
        abort_locked(COMPETITION_ERROR_CHASSIS);
        return;
    }
    /* 人工可能还按着方向键：先平滑停车，等下一个周期再启动跨线 */
    if (!wheels_stopped()) {
        chassis_stop();
        return;
    }

    const float cross_mm =
        mecanum_steps_to_mps((int32_t)DEBUG_RESUME_CROSS_STEPS) * 1000.0f;
    esp_err_t err = chassis_start_translation(0.0f, cross_mm, DEBUG_RESUME_CROSS_SPEED);
    if (err == ESP_OK) {
        /* 跨线阶段由底盘位置模式接管；关闭手动放行，避免方向键打断定步 */
        s_debug_paused = false;
        s_resume_crossing = true;
    } else if (err != ESP_ERR_INVALID_STATE) {
        abort_locked(COMPETITION_ERROR_CHASSIS);
    }
}

static void update_brake(bool source)
{
    bool stopped = true;
    float max_speed = 0.0f;
    for (int i = 0; i < 4; ++i) {
        float speed = fabsf(stepper_get_speed((stepper_axis_t)i));
        max_speed = fmaxf(max_speed, speed);
        if (speed > 1.0f) {
            stopped = false;
        }
    }
    if (stopped) {
        /* 三趟：以横线停靠点为里程计原点，回线时按净位移反向盲走，
           把入站盲走 + 视觉对位 + 搜索/提示位移一起算进去。 */
        if (s_lap_mode) {
            chassis_reset_odometry();
        }
        /* 站点横线离物料/靶环还有一段距离：先盲走到识别位，再开视觉 */
        if (source) {
            float dx = 0.0f, dy = 0.0f;
            if (s_lap_mode) {
                /* 三趟：第 n 趟在上一趟基础上多走一个物料间距 */
                source_entry_delta(s_placed_count, &dx, &dy);
            } else if (s_config.source_side_mm != 0 ||
                       s_config.source_forward_mm != 0) {
                /* 先向右横移，再向前直行（均为 mm） */
                dx = (float)s_config.source_side_mm;
                dy = (float)s_config.source_forward_mm;
            } else {
                /* 两项都为 0：兼容旧标定的纯前进距离 */
                dy = (float)s_config.source_enter_mm;
            }
            start_blind_move_xy(dx, dy, COMPETITION_SOURCE_PREP);
        } else {
            float mm = s_lap_mode
                           ? target_entry_mm(s_placed_count)
                           : (float)s_config.target_enter_mm;
            start_blind_move((int32_t)lroundf(mm), COMPETITION_TARGET_IDENTIFY);
        }
        return;
    }
    /* 刹车超时按当前加速度动态计算，低加速度（100 步/秒²）时 1.8s 远远不够。 */
    float accel = stepper_get_accel();
    if (accel < 1.0f) {
        accel = STEPPER_MIN_ACCEL;
    }
    int64_t allowance = (int64_t)(max_speed / accel * 1000.0f) + COMPETITION_BRAKE_MARGIN_MS;
    if (allowance < COMPETITION_BRAKE_TIMEOUT_MS) {
        allowance = COMPETITION_BRAKE_TIMEOUT_MS;
    }
    if (now_ms() - s_state_started_ms > allowance) {
        abort_locked(COMPETITION_ERROR_CHASSIS);
    }
}

/* 到站预备：底座到 base_pick、Z 到运输位后，等缓动完成 + 稳定时间再识别 */
static void update_source_prep(void)
{
    if (now_ms() - s_state_started_ms > COMPETITION_PREP_TIMEOUT_MS) {
        abort_locked(COMPETITION_ERROR_TIMEOUT);
        return;
    }
    /* 第一阶段：先等 Z 到运输位，再命令底座转 base_pick */
    if (!s_prep_base_started) {
        if (!chassis_lift_idle()) {
            s_prep_settle_ms = 0;
            return;
        }
        esp_err_t err = lu9685_move_deg(LU9685_CH_BASE,
                                        (float)s_config.manipulator.base_pick);
        if (err != ESP_OK) {
            abort_locked(COMPETITION_ERROR_SERVO);
            return;
        }
        s_prep_base_started = true;
        s_prep_settle_ms = 0;
        return;
    }
    if (!chassis_lift_idle() || lu9685_pos_move_active(LU9685_CH_BASE)) {
        s_prep_settle_ms = 0;
        return;
    }
    if (s_prep_settle_ms == 0) {
        s_prep_settle_ms = now_ms();
        return;
    }
    if (now_ms() - s_prep_settle_ms < s_config.manipulator.base_settle_ms) {
        return;
    }
    change_state(COMPETITION_SOURCE_IDENTIFY);
}

/**
 * @brief 到站识别 / 盲走后“瞬时检测提示 + 四向十字微扫”
 *
 * 仅当本次识别由 BLIND_MOVE 到达（s_blind_arrived）时启用：
 * 1) 偶发的瞬时 detected（不足以 stable）先当作方向提示，
 *    朝检测点方向以 10mm 小步试探；提示 2s 内有效。
 * 2) 没有提示时，再执行 8 步十字搜索：
 *    左 25 → 回 → 右 25 → 回 → 前 30 → 回 → 后 30 → 回。
 * 3) 任意时刻出现稳定 detected → 立即刹车并转 SOURCE_ALIGN。
 * 首次原地 pick_once/pick_two（未盲走）保持原来的原地等待逻辑。
 */
static void update_identify(bool source)
{
    /* 用“无进展”计时：每次成功发起移动都刷新，单步卡死才超时 */
    if (now_ms() - s_identify_progress_ms > COMPETITION_IDENTIFY_TIMEOUT_MS) {
        abort_locked(COMPETITION_ERROR_VISION_TIMEOUT);
        return;
    }
    if (s_search_deadline_ms != 0 && now_ms() > s_search_deadline_ms) {
        abort_locked(COMPETITION_ERROR_VISION_TIMEOUT);
        return;
    }

    vision_mode_t mode = source ? VISION_MODE_MATERIAL : VISION_MODE_RING;
    bool fresh = k230_link_result_fresh(mode);
    vision_result_t result = { 0 };
    bool detected = false;
    bool stable = false;
    if (fresh) {
        k230_link_get_result(&result);
        detected = result.received_ms >= s_vision_after_ms && result.detected;
        /* 物料必须带颜色；靶环改为灰度霍夫圆后没有颜色，允许 UNKNOWN */
        if (source && detected) {
            detected = result.color != VISION_COLOR_UNKNOWN;
        }
        stable = detected && result.stable &&
                 result.confidence >= s_config.vision_min_confidence;
    }

    /* 每个新的瞬时检测帧只记录一次方向，避免同帧被反复消费 */
    if (source && s_blind_arrived && detected &&
        result.received_ms != s_hint_last_result_ms) {
        s_hint_last_result_ms = result.received_ms;
        s_vision_hint_ms = now_ms();
        s_hint_dx = (int16_t)((int)result.cx - (int)s_config.material_target_cx);
        s_hint_dy = (int16_t)((int)result.cy - (int)s_config.material_target_cy);
    }

    /* 稳定目标：刹车并交给视觉伺服对位（物料/靶环共用） */
    if (stable) {
        if (s_search_moving || chassis_translation_active() ||
            chassis_translation_done()) {
            chassis_stop();
            s_search_moving = false;
        }
        if (source) {
            s_current_color = result.color;
            change_state(COMPETITION_SOURCE_ALIGN);
        } else {
            s_required_color = result.color;
            change_state(COMPETITION_TARGET_ALIGN);
        }
        return;
    }

    /* 只有物料站、且确实由定步盲走到达时才搜索 */
    if (!source || !s_blind_arrived) {
        return;
    }

    if (s_search_moving) {
        /* 十字搜索步：期间出现新的 detected 立即刹车，交给提示逻辑；
           提示修正步只走 10mm，让它走完再按最新帧决定，避免原地抖动。 */
        bool new_det = detected && result.received_ms > s_search_move_seen_ms;
        if (new_det && !s_search_hint_move) {
            chassis_stop();
            s_search_moving = false;
            s_search_settle_ms = now_ms();
            if (s_search_settle_ms == 0) {
                s_search_settle_ms = 1;
            }
            return;
        }
        if (chassis_translation_active()) {
            return;
        }
        chassis_stop();
        s_search_moving = false;
        s_search_settle_ms = now_ms();
        if (s_search_settle_ms == 0) {
            s_search_settle_ms = 1;
        }
        return;
    }
    if (s_search_settle_ms != 0) {
        if (now_ms() - s_search_settle_ms < COMPETITION_SEARCH_SETTLE_MS) {
            return;
        }
        s_search_settle_ms = 0;
        s_search_wait_ms = 0;
    }

    if (!stepper_chassis_enabled()) {
        abort_locked(COMPETITION_ERROR_CHASSIS);
        return;
    }

    /* ---- 优先：朝最近一次瞬时检测的方向做 10mm 试探 ---- */
    if (s_vision_hint_ms != 0 &&
        now_ms() - s_vision_hint_ms <= COMPETITION_HINT_TTL_MS) {
        int tol = (int)s_config.vision_tolerance_px;
        float dx = 0.0f, dy = 0.0f;
        if (abs((int)s_hint_dy) > tol) {
            float dir = VISION_SIGN_VX * (float)s_config.vision_y_sign *
                        (float)s_hint_dy;
            dx = (dir >= 0.0f) ? COMPETITION_HINT_STEP_MM
                               : -COMPETITION_HINT_STEP_MM;
        }
        if (abs((int)s_hint_dx) > tol) {
            float dir = VISION_SIGN_VY * (float)s_config.vision_x_sign *
                        (float)s_hint_dx;
            dy = (dir >= 0.0f) ? COMPETITION_HINT_STEP_MM
                               : -COMPETITION_HINT_STEP_MM;
        }
        if (dx != 0.0f || dy != 0.0f) {
            if (chassis_start_translation(dx, dy,
                                          COMPETITION_HINT_SPEED_SPS) == ESP_OK) {
                s_search_moving = true;
                s_search_hint_move = true;
                s_vision_hint_ms = 0;   /* 该次提示已消费，等新帧 */
                s_search_move_seen_ms = fresh ? result.received_ms : 0;
                if (s_search_deadline_ms == 0) {
                    s_search_deadline_ms = now_ms() + COMPETITION_SEARCH_TOTAL_MS;
                }
                s_identify_progress_ms = now_ms();
            }
            return;
        }
        /* 检测点已在准星内但仍不稳定：再等一小会看能否稳定 */
        s_vision_hint_ms = 0;
        s_search_wait_ms = now_ms() + COMPETITION_SEARCH_TRIGGER_MS;
        return;
    }

    /* ---- 兜底：四向十字微扫 ---- */
    if (s_search_step >= COMPETITION_SEARCH_STEPS) {
        /* 8 步往返走完仍无线索：结束，避免继续跑偏 */
        abort_locked(COMPETITION_ERROR_VISION_TIMEOUT);
        return;
    }
    if (now_ms() < s_search_wait_ms) {
        return;
    }
    /* 视觉帧不新鲜时不要盲目搜索，由无进展超时兜底 */
    if (!fresh) {
        return;
    }

    /* 以盲走停靠点为原点：1 左 / 2 回 / 3 右 / 4 回 / 5 前 / 6 回 / 7 后 / 8 回 */
    float dx = 0.0f, dy = 0.0f;
    switch (s_search_step) {
        case 0: dx = -COMPETITION_SEARCH_STEP_X_MM; break; /* 左：画面下方 */
        case 1: dx =  COMPETITION_SEARCH_STEP_X_MM; break; /* 回原点 */
        case 2: dx =  COMPETITION_SEARCH_STEP_X_MM; break; /* 右：画面上方 */
        case 3: dx = -COMPETITION_SEARCH_STEP_X_MM; break; /* 回原点 */
        case 4: dy =  COMPETITION_SEARCH_STEP_Y_MM; break; /* 前：画面左侧 */
        case 5: dy = -COMPETITION_SEARCH_STEP_Y_MM; break; /* 回原点 */
        case 6: dy = -COMPETITION_SEARCH_STEP_Y_MM; break; /* 后：画面右侧 */
        case 7: dy =  COMPETITION_SEARCH_STEP_Y_MM; break; /* 回原点 */
        default: break;
    }
    if (chassis_start_translation(dx, dy, COMPETITION_SEARCH_SPEED_SPS) == ESP_OK) {
        s_search_moving = true;
        s_search_hint_move = false;
        s_search_step++;
        s_search_move_seen_ms = result.received_ms;
        if (s_search_deadline_ms == 0) {
            s_search_deadline_ms = now_ms() + COMPETITION_SEARCH_TOTAL_MS;
        }
        s_identify_progress_ms = now_ms();
    }
    /* INVALID_STATE：上一段仍在低速停稳，下一拍重试 */
}

static void update_alignment(bool source)
{
    if (now_ms() - s_state_started_ms > COMPETITION_IDENTIFY_TIMEOUT_MS * 2) {
        chassis_stop();
        abort_locked(COMPETITION_ERROR_ALIGNMENT);
        return;
    }

    vision_mode_t mode = source ? VISION_MODE_MATERIAL : VISION_MODE_RING;
    vision_result_t result;
    bool valid = false;
    if (k230_link_result_fresh(mode)) {
        k230_link_get_result(&result);
        vision_color_t expected = source ? s_current_color : s_required_color;
        valid = result.received_ms >= s_vision_after_ms &&
                result.detected && result.stable &&
                result.color == expected &&
                result.confidence >= s_config.vision_min_confidence;
    }
    if (!valid) {
        /* 视觉短暂丢失时保持当前速度；超过 250ms 无有效目标就停车 */
        if (s_align_last_seen_ms == 0 ||
            now_ms() - s_align_last_seen_ms > 250) {
            chassis_set_velocity(0.0f, 0.0f, 0.0f);
        }
        return;
    }
    s_align_last_seen_ms = now_ms();
    if (s_align_iterations < 255) {
        s_align_iterations++;
    }

    int target_cx = source ? s_config.material_target_cx : s_config.ring_target_cx;
    int target_cy = source ? s_config.material_target_cy : s_config.ring_target_cy;
    int error_x = (int)result.cx - target_cx;
    int error_y = (int)result.cy - target_cy;
    int tolerance = s_config.vision_tolerance_px;

    /* 以 K230 准星区域为准；同时保留 ESP 容差判断，防止目标帧延迟时卡住。 */
    if (result.inside ||
        (abs(error_x) <= tolerance && abs(error_y) <= tolerance)) {
        chassis_stop();
        if (!source && s_place_mode) {
            /* 一键摆放：圆环对位完成，直接进入取料摆放 */
            change_state(COMPETITION_PLACE_ONE);
        } else {
            change_state(source ? COMPETITION_SOURCE_PICK_LOAD
                                : COMPETITION_TARGET_SELECT);
        }
        return;
    }

    /* 与手动遥控一致：直接给底盘 vx/vy，视觉每帧更新。
       摄像头旋转 90° 安装：图像 X 误差 -> 前后 Vy；图像 Y 误差 -> 左右 Vx。
       宏与网页 xsign/ysign 都保留，便于现场反极性。 */
    float align_sps = s_config.align_speed_sps;
    if (align_sps > VISION_FAR_MAX_SPS) {
        align_sps = VISION_FAR_MAX_SPS;
    }

    /* 接近准星时降增益并限制速度，抑制麦轮惯性超调/来回拉锯 */
    bool near = (abs(error_x) < VISION_NEAR_PX) ||
                (abs(error_y) < VISION_NEAR_PX);
    float cap_sps = near ? VISION_NEAR_MAX_SPS : VISION_FAR_MAX_SPS;
    if (cap_sps > align_sps) {
        cap_sps = align_sps;
    }
    float vmax = mecanum_steps_to_mps((int32_t)cap_sps);
    if (vmax < 0.03f) {
        vmax = 0.03f;
    } else if (vmax > 0.25f) {
        vmax = 0.25f;
    }
    const float kp = near ? 1.0f : 2.0f;   /* 1/s：近距离减半 */
    const float vmin = 0.02f;              /* 防止小误差时完全不动 */

    float vy = VISION_SIGN_VY * (float)s_config.vision_x_sign *
               (float)error_x * VISION_MM_PER_PX * kp / 1000.0f;
    float vx = VISION_SIGN_VX * (float)s_config.vision_y_sign *
               (float)error_y * VISION_MM_PER_PX * kp / 1000.0f;

    /* dx 驱动前后 Vy；dy 驱动左右 Vx */
    if (abs(error_x) <= tolerance) {
        vy = 0.0f;
    } else {
        if (vy > vmax) {
            vy = vmax;
        } else if (vy < -vmax) {
            vy = -vmax;
        }
        if (fabsf(vy) < vmin) {
            vy = copysignf(vmin, vy);
        }
    }
    if (abs(error_y) <= tolerance) {
        vx = 0.0f;
    } else {
        if (vx > vmax) {
            vx = vmax;
        } else if (vx < -vmax) {
            vx = -vmax;
        }
        if (fabsf(vx) < vmin) {
            vx = copysignf(vmin, vx);
        }
    }
    chassis_set_velocity(vx, vy, 0.0f);
}

static void update_manipulator_state(bool source)
{
    manipulator_status_t status = manipulator_update();
    if (status == MANIPULATOR_RUNNING) {
        return;
    }
    if (status == MANIPULATOR_ERROR) {
        abort_locked(COMPETITION_ERROR_MANIPULATOR);
        return;
    }
    if (status != MANIPULATOR_DONE) {
        return;
    }

    if (source) {
        /* 颜色台账按固定槽位记录 */
        if (s_current_color != VISION_COLOR_UNKNOWN &&
            tray_controller_mark_loaded(s_current_tray_slot, s_current_color) != ESP_OK) {
            abort_locked(COMPETITION_ERROR_TRAY);
            return;
        }
        s_picked_count++;
        if (s_lap_mode) {
            /* 三趟：本趟只取 1 件。回零后按摄像头视野方向脱离：
               视野下（底盘左）-70mm → 视野左（底盘前）+70mm，
               再盲走 2 秒清出本区域横线，最后才恢复循迹去靶区。 */
            s_forward_next_state = COMPETITION_TARGET_TRAVEL;
            start_blind_move_xy(-COMPETITION_POST_ACTION_LEFT_MM,
                                COMPETITION_POST_ACTION_FORWARD_MM,
                                COMPETITION_BLIND_FORWARD);
            return;
        }
        if (s_batch_picks > 0) {
            /* 就地连续抓取（pick_once / pick_two）：抓满目标数即结束；
               否则盲走到下一个物料，BLIND_MOVE 停稳后再进 SOURCE_PREP。 */
            if (s_picked_count >= s_batch_picks) {
                finish_locked();
            } else {
                start_blind_move(s_config.source_step_mm, COMPETITION_SOURCE_PREP);
            }
            return;
        }
        if (s_picked_count >= 3) {
            /* 本流程只做“赛道取料 → 装盘”：第三个物料放好后直接结束，
               不再回黑线去靶环区。靶环状态与脚本保留但不再进入。 */
            finish_locked();
        } else if (s_debug_mode) {
            /* 调试模式：每抓完一个都停车，人工遥控到下一个工位 */
            s_paused_from = COMPETITION_SOURCE_TRAVEL;
            s_pause_kind = DEBUG_STATION_SOURCE;
            change_state(COMPETITION_DEBUG_PAUSE);
        } else {
            /* 下一个物料在同一个物料区的下一站 */
            start_blind_move(s_config.source_step_mm, COMPETITION_SOURCE_PREP);
        }
    } else {
        tray_controller_mark_empty(s_current_tray_slot);
        s_placed_count++;
        if (s_lap_mode) {
            if (s_placed_count >= COMPETITION_LAPS) {
                /* 第三趟放完：先倒退 3 个物料间距 + 70mm 到原停车点；
                   到达后不在这里停，继续倒退找第一条横线，见 RETURN_HOME。 */
                float back_mm = 3.0f * fabsf((float)s_config.source_step_mm) +
                                COMPETITION_RETURN_EXTRA_MM;
                start_blind_move((int32_t)lroundf(-back_mm),
                                 COMPETITION_RETURN_HOME);
                return;
            }
            /* 摆放同理：回零后视野下（底盘左）-70mm → 视野左（底盘前）+70mm，
               再盲走 2 秒清出本区域横线，最后恢复循迹回源站。 */
            s_forward_next_state = COMPETITION_SOURCE_TRAVEL;
            start_blind_move_xy(-COMPETITION_POST_ACTION_LEFT_MM,
                                COMPETITION_POST_ACTION_FORWARD_MM,
                                COMPETITION_BLIND_FORWARD);
            return;
        }
        if (s_placed_count >= 3) {
            finish_locked();
        } else if (s_debug_mode) {
            s_paused_from = COMPETITION_TARGET_TRAVEL;
            s_pause_kind = DEBUG_STATION_TARGET;
            change_state(COMPETITION_DEBUG_PAUSE);
        } else {
            /* 直接盲走到下一个靶环，不再循迹 */
            start_blind_move(s_config.target_step_mm, COMPETITION_TARGET_IDENTIFY);
        }
    }
}

/* 一键摆放的单件动作：完成后标记空槽；还有物料则回到等待人工定位 */
static void update_place_one(void)
{
    manipulator_status_t status = manipulator_update();
    if (status == MANIPULATOR_RUNNING) {
        return;
    }
    if (status == MANIPULATOR_ERROR) {
        abort_locked(COMPETITION_ERROR_MANIPULATOR);
        return;
    }
    if (status != MANIPULATOR_DONE) {
        return;
    }
    tray_controller_mark_empty(s_current_tray_slot);
    s_placed_count++;
    if (s_placed_count >= s_batch_places) {
        /* 全部放完：回收臂到 90°，再结束 */
        change_state(COMPETITION_PLACE_STOW);
    } else {
        /* 保持 0°/运输位，向前盲走与取料时相同的间距，再重新识别下一个圆环 */
        start_blind_move(s_config.source_step_mm, COMPETITION_TARGET_IDENTIFY);
    }
}

static void competition_update(void)
{
    tray_controller_update();
    if (!s_running) {
        return;
    }
    int64_t current = now_ms();
    const bool paused = (s_state == COMPETITION_DEBUG_PAUSE);
    /* 人工抓取暂停期间不受 6 分钟总时限与 K230 在线状态约束，
       恢复时会把暂停时长从总时限中扣除。 */
    if (!paused && current - s_run_started_ms >= COMPETITION_RUN_LIMIT_MS) {
        abort_locked(COMPETITION_ERROR_TIMEOUT);
        return;
    }
    /* 当前流程不依赖 K230：视觉板断开时仍可人工对位并执行取放 */
    if (lu9685_pulse_faulted(LU9685_CH_TRAY)) {
        abort_locked(COMPETITION_ERROR_SERVO);
        return;
    }
    if (s_state_entry && !enter_state()) {
        return;
    }

    switch (s_state) {
        case COMPETITION_ARM_STOW:
            if (manipulator_update() == MANIPULATOR_ERROR) {
                abort_locked(COMPETITION_ERROR_MANIPULATOR);
            } else if (!manipulator_busy()) {
                /* 一键抓取（单件/两件）：先收臂到 90°/Z 最高，再进本站预备转 0° */
                change_state(s_batch_picks > 0 ? COMPETITION_SOURCE_PREP
                                               : COMPETITION_SOURCE_TRAVEL);
            }
            break;
        case COMPETITION_SOURCE_TRAVEL:
            update_travel(true);
            break;
        case COMPETITION_TARGET_TRAVEL:
            update_travel(false);
            break;
        case COMPETITION_SOURCE_BRAKE:
            update_brake(true);
            break;
        case COMPETITION_TARGET_BRAKE:
            update_brake(false);
            break;
        case COMPETITION_SOURCE_PREP:
            update_source_prep();
            break;
        case COMPETITION_SOURCE_IDENTIFY:
            update_identify(true);
            break;
        case COMPETITION_TARGET_IDENTIFY:
            update_identify(false);
            break;
        case COMPETITION_SOURCE_ALIGN:
            update_alignment(true);
            break;
        case COMPETITION_TARGET_ALIGN:
            update_alignment(false);
            break;
        case COMPETITION_SOURCE_PICK_LOAD:
            if (current - s_state_started_ms > COMPETITION_ACTION_TIMEOUT_MS) {
                abort_locked(COMPETITION_ERROR_TIMEOUT);
            } else {
                update_manipulator_state(true);
            }
            break;
        case COMPETITION_TARGET_SELECT:
            change_state(COMPETITION_TARGET_PLACE);
            break;
        case COMPETITION_TARGET_PLACE:
            if (current - s_state_started_ms > COMPETITION_ACTION_TIMEOUT_MS) {
                abort_locked(COMPETITION_ERROR_TIMEOUT);
            } else {
                update_manipulator_state(false);
            }
            break;
        case COMPETITION_PLACE_READY:
            if (manipulator_update() == MANIPULATOR_ERROR) {
                abort_locked(COMPETITION_ERROR_MANIPULATOR);
            } else if (!manipulator_busy()) {
                /* 已到 0°/运输位：先用 K230 识别圆环并对位 */
                change_state(COMPETITION_TARGET_IDENTIFY);
            }
            break;
        case COMPETITION_PLACE_ONE:
            if (current - s_state_started_ms > COMPETITION_ACTION_TIMEOUT_MS) {
                abort_locked(COMPETITION_ERROR_TIMEOUT);
            } else {
                update_place_one();
            }
            break;
        case COMPETITION_PLACE_STOW:
            if (current - s_state_started_ms > COMPETITION_ACTION_TIMEOUT_MS) {
                abort_locked(COMPETITION_ERROR_TIMEOUT);
            } else if (manipulator_update() == MANIPULATOR_ERROR) {
                abort_locked(COMPETITION_ERROR_MANIPULATOR);
            } else if (!manipulator_busy()) {
                /* 一抓一放：收臂回零（90° / Z 运输位）后直接切循迹继续跑 */
                finish_locked();
                chassis_set_mode(CHASSIS_MODE_LINE);
                s_state = COMPETITION_MANUAL;
                s_state_entry = false;
            }
            break;
        case COMPETITION_BLIND_MOVE:
            update_blind_move();
            break;
        case COMPETITION_BLIND_FORWARD:
            update_blind_forward();
            break;
        case COMPETITION_RETURN_HOME:
            update_return_home();
            break;
        case COMPETITION_IGNORE_LINES:
            if (current - s_state_started_ms > blind_timeout_ms()) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
            } else if (chassis_translation_active()) {
                break;
            } else if (!chassis_translation_done()) {
                abort_locked(COMPETITION_ERROR_CHASSIS);
            } else {
                chassis_stop();
                change_state(s_ignore_next_state);
            }
            break;
        case COMPETITION_DEBUG_PAUSE:
            update_debug_pause();
            break;
        case COMPETITION_FINISHED:
            /* 第三趟倒退回发车区后进入这里：停车、收尾 */
            finish_locked();
            break;
        default:
            break;
    }
}

static void competition_task(void *arg)
{
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();
    while (1) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(COMPETITION_PERIOD_MS));
        /* K230 触摸屏“一键发车”：与网页“启动完整比赛”等价。
           在拿比赛锁之前调用，competition_start() 自己会加锁。 */
        if (k230_link_take_start_request()) {
            (void)competition_start();
        }
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
            competition_update();
            xSemaphoreGive(s_lock);
        }
    }
}

esp_err_t competition_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }
    default_config(&s_config);
    s_state_started_ms = now_ms();   /* 未开赛时 state_ms 不应显示开机时长 */
    s_run_started_ms = 0;
    manipulator_init();
    tray_controller_init();
    station_detector_init(&s_station);
    apply_config();
    BaseType_t ret = xTaskCreatePinnedToCore(competition_task, "competition", 8192, NULL, 3, NULL, 1);
    return (ret == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t competition_start(void)
{
    if (safety_is_stopped()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    /* 只保留“不能重复启动”；其余启动前状态由这里主动清理/打开，不再拦用户。 */
    if (s_running) {
        result = ESP_ERR_INVALID_STATE;
    }
    if (result == ESP_OK) {
        /* 清掉残留动作，自动打开底盘/升降 EN，直接进入比赛 */
        chassis_stop();
        chassis_set_line_station_enabled(true);
        manipulator_abort();
        tray_controller_abort();
        lu9685_pulse_stop_all();
        stepper_set_chassis_enable(true);
        stepper_set_lift_enable(true);
        /* 固定物料盘没有转动：启动成功后才复位槽位台账 */
        tray_controller_set_zero();
        /* 约定：启动前人工把底座摆到运输角，这里把它声明为逻辑基准。 */
        lu9685_set_target_angle(LU9685_CH_BASE, s_config.manipulator.base_stow);
        apply_config();
        s_error = COMPETITION_ERROR_NONE;
        /* 全自动：三趟完整比赛；人工调试：保留旧的逐站暂停取料流程 */
        s_lap_mode = !s_debug_mode;
        s_batch_picks = 0;
        s_batch_places = 0;
        s_place_mode = false;
        s_blind_arrived = false;
        s_search_moving = false;
        s_forward_next_state = COMPETITION_TARGET_TRAVEL;
        s_home_phase = 0;
        s_picked_count = 0;
        s_placed_count = 0;
        s_current_color = VISION_COLOR_UNKNOWN;
        s_required_color = VISION_COLOR_UNKNOWN;
        s_debug_paused = false;
        s_resume_pending = false;
        s_resume_crossing = false;
        s_pause_started_ms = 0;
        s_run_started_ms = now_ms();
        s_running = true;
        change_state(COMPETITION_ARM_STOW);
    }
    xSemaphoreGive(s_lock);
    return result;
}

/* 一键抓取的公共启动：picks = 本次就地连续抓取的目标数（1 或 3）。
   前置检查（标定确认 / Z 零点 / K230 在线 / 两路 EN / 执行器静止）对两者一致。 */
static esp_err_t start_pick_batch(uint8_t picks)
{
    if (picks == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (safety_is_stopped()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    /* 一键抓取只要求 K230 在线；标定确认 / Z 零点 / EN 不再拦截。 */
    if (s_running) {
        result = ESP_ERR_INVALID_STATE;
    } else if (!k230_link_online()) {
        /* 没有视觉就无法对位，直接报错，不白等识别超时 */
        result = ESP_ERR_INVALID_STATE;
    }
    if (result == ESP_OK) {
        /* 自动打开底盘/升降 EN；车应已人工停在物料前，先停车，
           再直接进入本站预备+视觉+抓取 */
        stepper_set_chassis_enable(true);
        stepper_set_lift_enable(true);
        chassis_stop();
        tray_controller_set_zero();
        apply_config();
        s_error = COMPETITION_ERROR_NONE;
        s_lap_mode = false;
        s_batch_picks = picks;
        s_batch_places = 0;
        s_place_mode = false;
        s_blind_arrived = false;
        s_search_moving = false;
        s_forward_next_state = COMPETITION_TARGET_TRAVEL;
        s_home_phase = 0;
        s_picked_count = 0;
        s_placed_count = 0;
        s_current_color = VISION_COLOR_UNKNOWN;
        s_required_color = VISION_COLOR_UNKNOWN;
        s_debug_paused = false;
        s_resume_pending = false;
        s_resume_crossing = false;
        s_pause_started_ms = 0;
        s_run_started_ms = now_ms();
        s_running = true;
        /* 一键抓取也从收臂开始：张开 → Z 最高 → 底座 90°，
           再由 ARM_STOW 分支转到 SOURCE_PREP（底座 0°）。 */
        change_state(COMPETITION_ARM_STOW);
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_pick_once(void)
{
    return start_pick_batch(1);
}

esp_err_t competition_pick_two(void)
{
    return start_pick_batch(2);
}

/**
 * @brief 一键摆放：每次只放 1 件，放完收臂回零并切回循迹。
 *
 * 按托盘颜色台账自动挑一个已装物料（按底座角度从小到大）；
 * 台账为空时回退 1 号槽（tray_angles[0]）。K230 负责圆环对位。
 */
esp_err_t competition_place_start(void)
{
    if (safety_is_stopped()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    if (s_running) {
        result = ESP_ERR_INVALID_STATE;
    } else if (!k230_link_online()) {
        /* 摆放要用 K230 识别圆环并对位 */
        result = ESP_ERR_INVALID_STATE;
    } else {
        tray_status_t tray;
        tray_controller_get_status(&tray);
        uint8_t candidates[TRAY_SLOT_COUNT];
        uint8_t count = 0;
        for (uint8_t i = 0; i < TRAY_SLOT_COUNT; ++i) {
            if (tray.colors[i] != VISION_COLOR_UNKNOWN) {
                candidates[count++] = i;
            }
        }
        if (count == 0) {
            /* 台账为空（例如中间断过电）：回退 1 号槽，一次只放 1 件。 */
            candidates[0] = 0;
            count = 1;
        }
        /* 一次只放 1 件：在已装槽里选底座角度最小的那个 */
        uint8_t pick = candidates[0];
        for (uint8_t i = 1; i < count; ++i) {
            if (s_config.manipulator.tray_angles[candidates[i]] <
                s_config.manipulator.tray_angles[pick]) {
                pick = candidates[i];
            }
        }
        s_place_order[0] = pick;
        s_place_order_count = 1;
        s_batch_places = 1;
        s_place_mode = true;
        s_lap_mode = false;
        s_batch_picks = 0;   /* 网页显示改为摆放进度 */
        stepper_set_chassis_enable(true);
        stepper_set_lift_enable(true);
        chassis_stop();
        apply_config();
        s_error = COMPETITION_ERROR_NONE;
        s_placed_count = 0;
        s_blind_arrived = false;
        s_search_moving = false;
        s_current_color = VISION_COLOR_UNKNOWN;
        s_required_color = VISION_COLOR_UNKNOWN;
        s_debug_paused = false;
        s_resume_pending = false;
        s_resume_crossing = false;
        s_pause_started_ms = 0;
        s_run_started_ms = now_ms();
        s_running = true;
        change_state(COMPETITION_PLACE_READY);
    }
    xSemaphoreGive(s_lock);
    return result;
}

void competition_abort(competition_error_t error)
{
    /* 中止必须可靠落锁：锁持有者最多阻塞在几次 20ms I2C 写上，等待有限。
       之前用短超时会导致 running/state 未更新、舵机未被中止。 */
    if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
        abort_locked(error);
        xSemaphoreGive(s_lock);
    }
}

bool competition_auto_active(void)
{
    return s_running;
}

bool competition_debug_paused(void)
{
    /* 无锁读取：HTTP 手动命令不能被比赛状态锁阻塞 */
    return s_debug_paused;
}

esp_err_t competition_set_debug_mode(bool enable)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    if (s_running) {
        result = ESP_ERR_INVALID_STATE;
    } else {
        s_debug_mode = enable;
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_debug_vision(void)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_ERR_INVALID_STATE;
    if (s_running && s_state == COMPETITION_DEBUG_PAUSE && !s_resume_crossing) {
        vision_mode_t mode = (s_pause_kind == DEBUG_STATION_TARGET)
                                 ? VISION_MODE_RING : VISION_MODE_MATERIAL;
        result = k230_link_set_mode(mode);
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_debug_resume(void)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_ERR_INVALID_STATE;
    if (s_running && s_state == COMPETITION_DEBUG_PAUSE && !s_resume_crossing) {
        s_resume_pending = true;
        result = ESP_OK;
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_debug_execute(void)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_ERR_INVALID_STATE;
    /* 执行前要求：暂停中、未在跨线、四轮与升降静止、物料盘不在分度。
       全部满足后进入既有动作脚本状态，由 enter_state() 启动机械臂。 */
    if (s_running && s_state == COMPETITION_DEBUG_PAUSE && !s_resume_crossing &&
        !tray_controller_busy() && chassis_lift_idle() && wheels_stopped()) {
        /* 调试模式也尽量用最近 1s 的视觉结果：抓取时记录物料颜色，
           放置时自动把物料盘转到对应颜色槽位（找不到再退回手动转盘）。 */
        vision_result_t vision;
        k230_link_get_result(&vision);
        bool fresh = vision.received_ms > 0 &&
                     (now_ms() - vision.received_ms) < 1000;
        bool color_ok = fresh && vision.detected && vision.stable &&
                        vision.color > VISION_COLOR_UNKNOWN;
        if (s_pause_kind == DEBUG_STATION_SOURCE) {
            if (color_ok) {
                s_current_color = vision.color;
            }
            change_state(COMPETITION_SOURCE_PICK_LOAD);
            result = ESP_OK;
        } else if (s_pause_kind == DEBUG_STATION_TARGET) {
            if (color_ok) {
                s_required_color = vision.color;
            }
            if (tray_controller_find_color(s_required_color) >= 0) {
                change_state(COMPETITION_TARGET_SELECT);
            } else {
                /* 颜色台账不可用时退回槽 0，保证底座角度有定义 */
                manipulator_set_tray_slot(0);
                s_current_tray_slot = 0;
                change_state(COMPETITION_TARGET_PLACE);
            }
            result = ESP_OK;
        }
    }
    xSemaphoreGive(s_lock);
    return result;
}

void competition_get_status(competition_status_t *out)
{
    if (out == NULL) {
        return;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) != pdTRUE) {
        return;
    }
    *out = (competition_status_t) {
        .state = s_state,
        .error = s_error,
        .running = s_running,
        .debug_mode = s_debug_mode,
        .debug_paused = s_debug_paused,
        .resume_crossing = s_resume_crossing,
        .pause_kind = s_pause_kind,
        .config_confirmed = s_config_confirmed,
        .z_zero_valid = s_z_zero_valid,
        .picked_count = s_picked_count,
        .placed_count = s_placed_count,
        .batch_picks = s_batch_picks,
        .batch_places = s_batch_places,
        .align_iterations = s_align_iterations,
        .current_color = s_current_color,
        .required_color = s_required_color,
        .z_position = stepper_get_position(AXIS_LIFT),
        .state_elapsed_ms = now_ms() - s_state_started_ms,
        .run_elapsed_ms = s_run_started_ms > 0 ? now_ms() - s_run_started_ms : 0,
    };
    tray_controller_get_status(&out->tray);
    k230_link_get_status(&out->link);
    k230_link_get_result(&out->vision);
    xSemaphoreGive(s_lock);
}

void competition_get_config(competition_config_t *out)
{
    if (out != NULL && xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        *out = s_config;
        xSemaphoreGive(s_lock);
    }
}

esp_err_t competition_set_config(const competition_config_t *config, bool confirm)
{
    if (config == NULL || !valid_config(config)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    /* 调试暂停时允许“示教/改参数”：此时执行器静止，apply_config 安全 */
    if ((s_running && s_state != COMPETITION_DEBUG_PAUSE) || tray_controller_busy()) {
        result = ESP_ERR_INVALID_STATE;
    } else {
        s_config = *config;
        s_config_confirmed = confirm;
        apply_config();
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_confirm_config(void)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    if ((s_running && s_state != COMPETITION_DEBUG_PAUSE) ||
        !valid_config(&s_config)) {
        result = ESP_ERR_INVALID_STATE;
    } else {
        s_config_confirmed = true;
        apply_config();
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_set_z_limits(int32_t z_min, int32_t z_max)
{
    int32_t bound = Z_LIMIT_BOUND_STEPS * LIFT_MICROSTEP;
    if (z_min < -bound) {
        z_min = -bound;
    }
    if (z_max > bound) {
        z_max = bound;
    }
    if (z_min >= z_max ||
        (int64_t)z_max - z_min < Z_MIN_TRAVEL_STEPS * LIFT_MICROSTEP) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    if (s_running) {
        result = ESP_ERR_INVALID_STATE;
    } else {
        s_config.manipulator.z_min = z_min;
        s_config.manipulator.z_max = z_max;
        /* 限位优先级最高：运输/动作 Z 超出时直接夹紧到限位内 */
        manipulator_clamp_z_targets(&s_config.manipulator, z_min, z_max);
        apply_config();
        settings_save_competition(&s_config, s_config_confirmed);
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_reset_z_limits(void)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    if (s_running) {
        result = ESP_ERR_INVALID_STATE;
    } else {
        s_config.manipulator.z_transport = DEFAULT_Z_TRANSPORT_STEPS;
        s_config.manipulator.z_min = DEFAULT_Z_MIN_STEPS * LIFT_MICROSTEP;
        s_config.manipulator.z_max = DEFAULT_Z_MAX_STEPS * LIFT_MICROSTEP;
        s_config.manipulator.z_ground_pick =
            DEFAULT_Z_GROUND_PICK_STEPS * LIFT_MICROSTEP;
        s_config.manipulator.z_tray = DEFAULT_Z_TRAY_STEPS * LIFT_MICROSTEP;
        s_config.manipulator.z_ground_place =
            DEFAULT_Z_GROUND_PLACE_STEPS * LIFT_MICROSTEP;
        apply_config();
        settings_save_competition(&s_config, s_config_confirmed);
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_reset_gripper(void)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    if (s_running) {
        result = ESP_ERR_INVALID_STATE;
    } else {
        s_config.manipulator.gripper_open = DEFAULT_GRIPPER_OPEN_DEG;
        s_config.manipulator.gripper_closed = DEFAULT_GRIPPER_CLOSED_DEG;
        s_config.manipulator.gripper_min_deg = DEFAULT_GRIPPER_MIN_DEG;
        apply_config();
        settings_save_competition(&s_config, s_config_confirmed);
        /* 复位后转到默认张开角，便于确认机械状态 */
        lu9685_move_deg(LU9685_CH_GRIPPER, (float)DEFAULT_GRIPPER_OPEN_DEG);
    }
    xSemaphoreGive(s_lock);
    return result;
}

esp_err_t competition_set_z_zero(void)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t result = ESP_OK;
    /* 必须完全静止（含尚未生效的 jog 指令）才能取零点。 */
    if (s_running || !chassis_lift_idle()) {
        result = ESP_ERR_INVALID_STATE;
    } else {
        /* 零点平移时同步平移已标定的上下限，保证物理限位不随坐标零点改变 */
        int32_t pos = stepper_get_position(AXIS_LIFT);
        bool cfg_changed = false;
        if (pos != 0) {
            s_config.manipulator.z_min -= pos;
            s_config.manipulator.z_max -= pos;
            cfg_changed = true;
        }
        /* 该按钮的语义就是“当前位置 = 运输高度”，所以运输 Z 归零 */
        if (s_config.manipulator.z_transport != 0) {
            s_config.manipulator.z_transport = 0;
            cfg_changed = true;
        }
        if (cfg_changed) {
            chassis_set_lift_limits(s_config.manipulator.z_min,
                                    s_config.manipulator.z_max);
            settings_save_competition(&s_config, s_config_confirmed);
        }
        result = stepper_set_position(AXIS_LIFT, 0);
        if (result == ESP_OK) {
            s_z_zero_valid = true;
        }
    }
    xSemaphoreGive(s_lock);
    return result;
}

const char *competition_state_name(competition_state_t state)
{
    static const char *const names[] = {
        "MANUAL", "ARM_STOW", "SOURCE_TRAVEL", "SOURCE_BRAKE",
        "SOURCE_PREP", "SOURCE_IDENTIFY", "SOURCE_ALIGN", "SOURCE_PICK_LOAD",
        "TARGET_TRAVEL", "TARGET_BRAKE", "TARGET_IDENTIFY", "TARGET_ALIGN",
        "TARGET_SELECT", "TARGET_PLACE", "PLACE_READY", "PLACE_ONE",
        "PLACE_STOW", "BLIND_MOVE", "BLIND_FORWARD", "IGNORE_LINES",
        "RETURN_HOME", "DEBUG_PAUSE", "FINISHED", "ABORTED",
    };
    return (state <= COMPETITION_ABORTED) ? names[state] : "UNKNOWN";
}

const char *competition_error_name(competition_error_t error)
{
    static const char *const names[] = {
        "NONE", "VISION_LINK", "VISION_TIMEOUT", "ALIGNMENT",
        "TRAY", "MANIPULATOR", "CHASSIS", "SENSOR", "SERVO", "TIMEOUT", "MANUAL_STOP",
    };
    return (error <= COMPETITION_ERROR_MANUAL_STOP) ? names[error] : "UNKNOWN";
}
