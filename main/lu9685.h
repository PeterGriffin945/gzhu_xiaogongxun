/**
 * @file lu9685.h
 * @brief LU9685 16 路舵机驱动与连续舵机安全点动
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 舵机控制模式：位置舵机（MG996 类）写一次角度即到位保持；
   连续旋转舵机（当前仅 CH4 物料盘）使用定时点动。 */
typedef enum {
    LU9685_MODE_POSITION = 0,
    LU9685_MODE_CONTINUOUS = 1,
} lu9685_mode_t;

/** 逻辑角度软限位（度）。位置舵机所有运动都会被限制在该区间内。 */
esp_err_t lu9685_set_limits_deg(uint8_t channel, float min_deg, float max_deg);

/** 位置舵机：走到指定逻辑角度（度）并保持；连续舵机返回错误。 */
esp_err_t lu9685_move_deg(uint8_t channel, float deg);

/** 当前逻辑角度（度）。 */
float lu9685_get_pos_deg(uint8_t channel);

/** 位置舵机缓动是否仍在进行。 */
bool lu9685_pos_move_active(uint8_t channel);

esp_err_t lu9685_init(void);
bool lu9685_available(void);
bool lu9685_pulse_ready(void);
esp_err_t lu9685_set_angle(uint8_t channel, uint8_t angle);
uint8_t lu9685_get_angle(uint8_t channel);
esp_err_t lu9685_set_center(uint8_t channel, uint8_t angle);
uint8_t lu9685_get_center(uint8_t channel);
esp_err_t lu9685_pulse_start(uint8_t channel, uint8_t speed_angle,
                             uint32_t duration_ms, int stop_angle);

/**
 * @brief 带柔启动/柔停止的连续舵机点动
 *
 * 开始时先写 1/3 速角，soft_ms 后切到全速；结束前 soft_ms 再回落到 1/3 速角，
 * 最后写停止角。soft_ms=0 等价于 lu9685_pulse_start()。
 */
esp_err_t lu9685_pulse_start_ramped(uint8_t channel, uint8_t speed_angle,
                                    uint32_t duration_ms, int stop_angle,
                                    uint32_t soft_ms);

/** 直接声明逻辑角度（不转动）。用于开赛前把“底座当前姿态”标为运输角。 */
esp_err_t lu9685_set_target_angle(uint8_t channel, uint16_t angle);
esp_err_t lu9685_pulse_cancel(uint8_t channel);
bool lu9685_pulse_active(uint8_t channel);
bool lu9685_pulse_faulted(uint8_t channel);
void lu9685_pulse_stop_all(void);

/** 急停：取消所有定时器，位置舵机保持当前角度（不产生新动作）。 */
void lu9685_hold_all(void);

#ifdef __cplusplus
}
#endif
