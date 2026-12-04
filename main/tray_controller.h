#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "vision_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TRAY_SLOT_COUNT 3   /* 实物托盘 3 槽，每格 120° */

/* 托盘定时分度的默认值与合法范围（competition 校验与控制器共用）。 */
#define TRAY_DEFAULT_SPEED_ANGLE 75
#define TRAY_DEFAULT_INDEX_MS    2200
#define TRAY_DEFAULT_SOFT_MS     300
#define TRAY_SPEED_ANGLE_MIN     1
#define TRAY_SPEED_ANGLE_MAX     89
#define TRAY_INDEX_MS_MIN        20
#define TRAY_INDEX_MS_MAX        10000
#define TRAY_SOFT_MS_MAX         2000

typedef enum {
    TRAY_MOTION_IDLE = 0,
    TRAY_MOTION_RUNNING,
    TRAY_MOTION_DONE,
    TRAY_MOTION_ERROR,
} tray_motion_status_t;

typedef struct {
    bool zero_valid;
    uint8_t current_slot;
    uint8_t target_slot;
    uint8_t speed_angle;
    uint32_t index_duration_ms;
    uint32_t soft_ms;          /* 柔启动/柔停止时间 */
    tray_motion_status_t motion;
    vision_color_t colors[TRAY_SLOT_COUNT];
    esp_err_t last_error;
} tray_status_t;

void tray_controller_init(void);
esp_err_t tray_controller_set_zero(void);
esp_err_t tray_controller_start_next(void);
esp_err_t tray_controller_start_to(uint8_t target_slot);
void tray_controller_update(void);
void tray_controller_abort(void);
bool tray_controller_busy(void);
void tray_controller_get_status(tray_status_t *out);
esp_err_t tray_controller_mark_loaded(uint8_t slot, vision_color_t color);
esp_err_t tray_controller_mark_empty(uint8_t slot);
int tray_controller_find_color(vision_color_t color);

#ifdef __cplusplus
}
#endif
