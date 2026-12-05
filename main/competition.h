#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "k230_link.h"
#include "manipulator.h"
#include "station_detector.h"
#include "tray_controller.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    COMPETITION_MANUAL = 0,
    COMPETITION_ARM_STOW,
    COMPETITION_SOURCE_TRAVEL,
    COMPETITION_SOURCE_BRAKE,
    COMPETITION_SOURCE_PREP,   /* 到站预备：底座转 base_pick、Z 回运输位，等稳定 */
    COMPETITION_SOURCE_IDENTIFY,
    COMPETITION_SOURCE_ALIGN,
    COMPETITION_SOURCE_PICK_LOAD,
    COMPETITION_TARGET_TRAVEL,
    COMPETITION_TARGET_BRAKE,
    COMPETITION_TARGET_IDENTIFY,
    COMPETITION_TARGET_ALIGN,
    COMPETITION_TARGET_SELECT,
    COMPETITION_TARGET_PLACE,
    COMPETITION_PLACE_READY,   /* 摆放前：夹爪张开、Z 工位上、底座 0° */
    COMPETITION_PLACE_ONE,     /* 从托盘取 1 个物料放到 0° 地面 */
    COMPETITION_PLACE_STOW,    /* 摆放完成：回零位（底座 90°） */
    COMPETITION_BLIND_MOVE,    /* 离开/返回黑线的定步盲走 */
    COMPETITION_BLIND_FORWARD, /* 70/70 后盲走固定时间，再切回循迹 */
    COMPETITION_IGNORE_LINES,  /* 取放回线后直行忽略同区域后续横线 */
    COMPETITION_RETURN_HOME,   /* 第三趟倒车：越过停车点找第一条横线，再后退 90mm */
    COMPETITION_DEBUG_PAUSE,   /* 逢横线即停：等待 Web 人工抓取 */
    COMPETITION_FINISHED,
    COMPETITION_ABORTED,
} competition_state_t;

typedef enum {
    COMPETITION_ERROR_NONE = 0,
    COMPETITION_ERROR_VISION_LINK,
    COMPETITION_ERROR_VISION_TIMEOUT,
    COMPETITION_ERROR_ALIGNMENT,
    COMPETITION_ERROR_TRAY,
    COMPETITION_ERROR_MANIPULATOR,
    COMPETITION_ERROR_CHASSIS,
    COMPETITION_ERROR_SENSOR,
    COMPETITION_ERROR_SERVO,
    COMPETITION_ERROR_TIMEOUT,
    COMPETITION_ERROR_MANUAL_STOP,
} competition_error_t;

typedef struct {
    manipulator_config_t manipulator;
    uint16_t material_target_cx;
    uint16_t material_target_cy;
    uint16_t ring_target_cx;
    uint16_t ring_target_cy;
    uint16_t vision_tolerance_px;
    uint8_t vision_min_confidence;
    uint8_t max_align_iterations;
    int8_t vision_x_sign;
    int8_t vision_y_sign;
    float align_nudge_mm;
    float align_speed_sps;
    uint8_t tray_speed_angle;
    uint32_t tray_index_ms;
    uint32_t tray_soft_ms;     /* 物料盘柔启动/柔停止时间 */
    /* 视觉对中：固定用 86° 正转 / 94° 反转；900ms ≈ 60° */
    uint8_t tray_vision_speed; /* 正转速度角，反转自动取 180-该值 */
    uint32_t tray_vision_ms60; /* 转 60° 的时间 ms */
    uint32_t tray_vision_step_ms; /* 单次视觉修正脉冲 ms */
    /* 盲走距离 mm（正=前进，负=后退）：物料之间的间距、抓完 3 个后回黑线等。
       source_enter_mm 仅作为旧标定回退：新的进站盲走用下面的两项。 */
    int32_t source_enter_mm;
    int32_t source_step_mm;
    int32_t source_exit_mm;
    int32_t target_enter_mm;
    int32_t target_step_mm;
    /* 物料盘视觉分度：K230 检测槽中心黑胶带，ESP 小步转 MG90S 直到居中。
       关掉则退回原来的定时 120° 分度。 */
    uint8_t tray_vision_enable;
    uint16_t tray_target_cx;
    uint16_t tray_target_cy;
    uint16_t tray_tolerance_px;
    uint16_t tray_step_ms;
    uint8_t tray_max_steps;
    int8_t tray_dir_sign;
    station_detector_config_t station;
    /* 巡线停车点到第一个物料的进站盲走：
       先向右（Vx>0）走 source_side_mm，再向前（Vy>0）走 source_forward_steps 微步。
       两项都为 0 时回退使用旧 source_enter_mm 的前进距离。 */
    int32_t source_side_mm;
    /* 已废弃：旧版以微步记录的前进距离；新代码用 source_forward_mm，
       启动/迁移时会把旧值换算成 mm。 */
    int32_t source_forward_steps;
    /* 取/放回线后，直行忽略同一区域后续横线的距离 mm（正=前进，0=关闭）。
       物料区/靶区共用；通常取 300，覆盖第 2、3 条横线。 */
    int32_t station_ignore_mm;
    /* 源站：向右走完后再向前走多少 mm（正=前进）。 */
    int32_t source_forward_mm;
} competition_config_t;

#define COMPETITION_STATION_IGNORE_MM_DEFAULT 300

typedef struct {
    competition_state_t state;
    competition_error_t error;
    bool running;
    bool debug_mode;        /* 调试模式：检测到横线后停车，人工遥控/执行 */
    bool debug_paused;      /* 站点暂停中，允许 Web 手动接管 */
    bool resume_crossing;   /* 恢复后正在定步跨出横线 */
    uint8_t pause_kind;     /* 0 无 / 1 物料站 / 2 靶环站 */
    bool config_confirmed;
    bool z_zero_valid;
    uint8_t picked_count;
    uint8_t placed_count;
    uint8_t batch_picks;    /* 本次就地连续抓取目标数：0=完整流程 / 1 / 2 */
    uint8_t batch_places;   /* 本次一键摆放目标数（固定 1，放完切循迹） */
    uint8_t align_iterations;
    vision_color_t current_color;
    vision_color_t required_color;
    int32_t z_position;
    int64_t state_elapsed_ms;
    int64_t run_elapsed_ms;
    tray_status_t tray;
    k230_link_status_t link;
    vision_result_t vision;
} competition_status_t;

esp_err_t competition_init(void);
esp_err_t competition_start(void);
/** 一键抓取：车已停在物料前时，自动 0°→视觉对位→抓取装盘一个物料后结束。 */
esp_err_t competition_pick_once(void);
/**
 * @brief 一键抓取两件（第一趟）：车已停在第 1 个物料前时，连续抓取 2 个物料。
 *
 * 序列：ARM_STOW → SOURCE_PREP → IDENTIFY → ALIGN → PICK_LOAD；
 * 第 1 个装盘后盲走 source_step_mm（正=前进 Vy>0）到第 2 个物料，
 * 第 2 个装盘后进入 FINISHED 停车。前置检查与 competition_pick_once() 完全一致。
 * 装盘从最里侧槽开始：第 1 个 → tray_angles[2]（180°），第 2 个 → [1]；
 * 最外侧 tray_angles[0]（≈102°）留给第二趟的 competition_pick_once()。
 */
esp_err_t competition_pick_two(void);

/**
 * @brief 一键摆放（每次只放 1 件）：机械臂先到 0°/工位上，
 *        用 K230 识别圆环并对位，然后按角度从小到大选 1 个已装槽，
 *        取料放到 0° 地面；收臂回 90°/Z 运输位后自动切回 PID 循迹。
 *
 * 按托盘颜色台账自动识别已装物料；台账为空时回退 1 号槽（tray_angles[0]）。
 */
esp_err_t competition_place_start(void);
void competition_abort(competition_error_t error);

/**
 * @brief 设置升降上下限（优先于动作 Z）
 *
 * 若动作 Z 超出新限位，会被自动夹紧到限位内并保存；用于保证物理限位始终最高优先级。
 */
esp_err_t competition_set_z_limits(int32_t z_min, int32_t z_max);

/** 恢复默认升降限位与动作 Z（恢复模式，防止标定后调不回来）。 */
esp_err_t competition_reset_z_limits(void);

/** 恢复默认夹爪标定（张开 120° / 夹紧 60° / 零位下限 0）。 */
esp_err_t competition_reset_gripper(void);

/**
 * @brief 是否处于“逢横线即停”的人工抓取暂停
 *
 * 只读 volatile 标志，不获取 s_lock；Web 手动命令可直接调用，不会被状态机阻塞。
 */
bool competition_debug_paused(void);

/** 请求恢复循迹：底盘先定步前移跨出横线，再重置站点检测并回到原循迹状态。 */
esp_err_t competition_debug_resume(void);

/**
 * @brief 执行本站动作（人工将车停到目标位置后调用）
 *
 * 物料站 → 启动“地面抓取 → 装盘”脚本；靶环站 → 启动“盘内取出 → 放置”脚本。
 * 仅在 DEBUG_PAUSE、执行器静止且物料盘空闲时成功。全程不依赖 K230 视觉。
 */
esp_err_t competition_debug_execute(void);
/** 调试模式：横线停车后人工遥控/执行；比赛模式：全自动盲走+识别。 */
esp_err_t competition_set_debug_mode(bool enable);

/** 调试暂停时打开 K230 识别（物料站 MATERIAL / 靶环站 RING）。 */
esp_err_t competition_debug_vision(void);

bool competition_auto_active(void);
void competition_get_status(competition_status_t *out);
void competition_get_config(competition_config_t *out);
esp_err_t competition_set_config(const competition_config_t *config, bool confirm);
esp_err_t competition_set_z_zero(void);
esp_err_t competition_confirm_config(void);
const char *competition_state_name(competition_state_t state);
const char *competition_error_name(competition_error_t error);

#ifdef __cplusplus
}
#endif
