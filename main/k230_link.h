#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "vision_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    vision_mode_t mode;
    vision_color_t color;
    bool detected;
    bool stable;
    bool inside;        /* K230 准星区域判定：物料中心落在准星方框内 */
    uint16_t cx;
    uint16_t cy;
    uint16_t area;
    uint8_t confidence;
    uint8_t seq;
    int64_t received_ms;
} vision_result_t;

/* 与 K230 端 struct.unpack("<18b16H5B") 一一对应，必须 packed（55 字节） */
#define K230_VISION_FLAG_STRICT_ROI       0x01
#define K230_VISION_FLAG_SHAPE_FILTER     0x02
#define K230_VISION_FLAG_COLOR_FILTER     0x04
#define K230_VISION_FLAG_PICK_BY_DISTANCE 0x08
#define K230_VISION_FLAG_HMIRROR          0x10
#define K230_VISION_FLAG_VMIRROR          0x20

typedef struct __attribute__((packed)) {
    int8_t thresholds[3][6];          /* 红/绿/蓝 的 Lmin,Lmax,Amin,Amax,Bmin,Bmax */
    uint16_t material_roi[4];         /* x,y,w,h */
    uint16_t ring_roi[4];
    uint16_t material_min_pixels;
    uint16_t material_min_area;
    uint16_t ring_min_pixels;
    uint16_t ring_min_area;
    uint8_t material_min_fill;        /* 百分比 0~100 */
    uint8_t ring_min_fill;
    uint8_t material_min_round;
    uint8_t ring_min_round;
    uint16_t material_max_aspect_x100;/* 1.65 -> 165 */
    uint16_t ring_max_aspect_x100;
    uint32_t material_max_area;
    uint32_t ring_max_area;
    uint8_t flags;                    /* K230_VISION_FLAG_* */
} k230_vision_config_t;

typedef struct {
    vision_mode_t requested_mode;
    vision_mode_t ack_mode;
    uint8_t last_command_seq;
    uint8_t last_ack_command_seq;
    uint8_t last_rx_seq;
    int64_t last_rx_ms;
    uint32_t valid_frames;
    uint32_t crc_errors;
    uint8_t flip_flags;     /* K230 回报：bit0 左右翻转，bit1 上下翻转 */
    bool driver_ready;
} k230_link_status_t;

esp_err_t k230_link_init(void);
esp_err_t k230_link_set_mode(vision_mode_t mode);
/** 设置 K230 屏幕准星位置与区域半宽；会缓存并周期重发。x/y 为 VGA 像素。 */
void k230_link_set_target(uint16_t x, uint16_t y, uint16_t region);

/** 控制 K230 左右/上下翻转；会缓存并周期重发，K230 通过 FLIP_STATE 回报。 */
void k230_link_set_flip(bool hmirror, bool vmirror);

/** 当前 K230 视觉参数默认值（与 servo_align.py 顶部一致）。 */
void k230_vision_config_default(k230_vision_config_t *cfg);
/** 设置并缓存 K230 视觉参数；在线时立即下发，心跳会周期重发。 */
void k230_link_set_vision_config(const k230_vision_config_t *cfg);
/** 读取缓存的 K230 视觉参数；返回 false 表示尚未配置。 */
bool k230_link_get_vision_config(k230_vision_config_t *out);
bool k230_link_online(void);
bool k230_link_result_fresh(vision_mode_t mode);
void k230_link_get_result(vision_result_t *out);
void k230_link_get_status(k230_link_status_t *out);

#ifdef __cplusplus
}
#endif
