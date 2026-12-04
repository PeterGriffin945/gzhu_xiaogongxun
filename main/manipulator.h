#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MANIPULATOR_OP_STOW = 0,
    MANIPULATOR_OP_PICK_AND_LOAD,
    MANIPULATOR_OP_UNLOAD_AND_PLACE,
    MANIPULATOR_OP_PLACE_READY,   /* 人工定位前：夹爪张开、Z 运输位、底座 0° */
    MANIPULATOR_OP_PLACE_ONE,     /* 从托盘取 1 个物料并放到 0° 地面，结束后停在 0° */
} manipulator_operation_t;

typedef enum {
    MANIPULATOR_IDLE = 0,
    MANIPULATOR_RUNNING,
    MANIPULATOR_DONE,
    MANIPULATOR_ERROR,
} manipulator_status_t;

typedef struct {
    int32_t z_transport;
    int32_t z_ground_pick;
    int32_t z_tray;
    int32_t z_ground_place;
    int32_t z_min;              /* 升降最低位置（允许负值） */
    int32_t z_max;              /* 升降最高位置 */
    uint16_t base_stow;     /* CH0 位置舵机：绝对角度 0~180° */
    uint16_t base_pick;
    uint16_t base_tray;     /* 旧单盘位角，保留兼容；实际使用 tray_angles[] */
    uint16_t base_place;
    /* 固定在车架上的 3 个物料盘对应底座角度 */
    uint16_t tray_angles[3];
    /* CH8 夹爪：位置舵机，张开/夹紧为绝对角度 0~180° */
    uint16_t gripper_open;
    uint16_t gripper_closed;
    /* 闭爪零位（下限）：夹爪角度不允许低于该值，防止顶死/堵转 */
    uint16_t gripper_min_deg;
    uint16_t base_settle_ms;
    uint16_t gripper_settle_ms;
    float lift_speed_sps;
} manipulator_config_t;

void manipulator_init(void);
void manipulator_configure(const manipulator_config_t *config);

/** 把 4 个动作 Z 目标就地夹紧到 [lo, hi]；lo >= hi 时不修改。 */
void manipulator_clamp_z_targets(manipulator_config_t *m, int32_t lo, int32_t hi);
/** 选择当前物料盘槽位（0~2），PICK/UNLOAD 脚本的 BASE_TRAY 使用对应角度。 */
void manipulator_set_tray_slot(uint8_t slot);
esp_err_t manipulator_start(manipulator_operation_t operation);
manipulator_status_t manipulator_update(void);
bool manipulator_busy(void);
void manipulator_abort(void);

#ifdef __cplusplus
}
#endif
