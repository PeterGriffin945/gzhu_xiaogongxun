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

typedef struct {
    vision_mode_t requested_mode;
    vision_mode_t ack_mode;
    uint8_t last_ack_command_seq;
    int64_t last_rx_ms;
    uint32_t valid_frames;
    uint8_t flip_flags;     /* K230 回报：bit0 左右翻转，bit1 上下翻转 */
    bool driver_ready;
} k230_link_status_t;

esp_err_t k230_link_init(void);
esp_err_t k230_link_set_mode(vision_mode_t mode);
/** 设置 K230 屏幕准星位置与区域半宽；会缓存并周期重发。x/y 为 VGA 像素。 */
void k230_link_set_target(uint16_t x, uint16_t y, uint16_t region);

/** 控制 K230 左右/上下翻转；会缓存并周期重发，K230 通过 FLIP_STATE 回报。 */
void k230_link_set_flip(bool hmirror, bool vmirror);

/** 抓取确认后让 K230 全屏亮该物料颜色 duration_ms 毫秒；K230 离线时忽略。 */
esp_err_t k230_link_flash_color(vision_color_t color, uint16_t duration_ms);

/** K230 触摸屏“一键发车”请求：取走一次请求（读取并清零）。 */
bool k230_link_take_start_request(void);

bool k230_link_online(void);
bool k230_link_result_fresh(vision_mode_t mode);
void k230_link_get_result(vision_result_t *out);
void k230_link_get_status(k230_link_status_t *out);

#ifdef __cplusplus
}
#endif
