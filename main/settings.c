/**
 * @file settings.c
 * @brief 调参参数 NVS 持久化
 */
#include "settings.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"

#include "app_config.h"
#include "chassis.h"
#include "k230_link.h"
#include "line_follow.h"
#include "lu9685.h"
#include "stepper.h"

#define SETTINGS_NAMESPACE "tuning"
#define SETTINGS_KEY       "blob"
#define SETTINGS_COMP_KEY  "comp"
#define SETTINGS_K230VIS_KEY "k230vis"
#define SETTINGS_K230FLIP_KEY "k2flip"
#define SETTINGS_MAGIC     0x54554E45U   /* 'TUNE' */
#define COMP_SETTINGS_MAGIC 0x434F4D50U  /* 'COMP' */
#define K230VIS_MAGIC      0x4B325643U   /* 'K2VC' */
#define K230VIS_VERSION    1
#define K230FLIP_MAGIC     0x4B32464CU   /* 'K2FL' */
#define K230FLIP_VERSION   1
/* v15：进站盲走新增 source_side_mm / source_forward_steps（v14 自动迁移，值为 0）。 */
#define COMP_SETTINGS_VERSION 15
/* v2：速度/加速度单位从整步改为 1/16 微步，旧值必须丢弃后按新默认重来 */
#define SETTINGS_VERSION   2
#define SETTINGS_DEBOUNCE_US (2 * 1000 * 1000)

static const char *TAG = "settings";

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    float kp;
    float ki;
    float kd;
    float threshold;
    float max_omega;
    float accel;
    float chassis_sps;
    float lift_sps;
    uint8_t black_high;
    uint8_t reverse;
    uint8_t proto;          /* 已废弃：保留字段以兼容旧布局，固定为 0 */
    uint8_t center[3];      /* CH0 / CH4 / CH8 */
    uint8_t reserved[9];
} settings_blob_t;

/* 机械臂/舵机标定：所有动作步骤共用同一份配置，整体保存/读取 */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint8_t confirmed;
    uint8_t reserved[3];
    competition_config_t config;
} competition_blob_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    k230_vision_config_t config;
} k230_vision_blob_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint8_t flags;
} k230_flip_blob_t;

static SemaphoreHandle_t s_mutex;
static portMUX_TYPE s_state_mux = portMUX_INITIALIZER_UNLOCKED;
static bool s_dirty;
static int64_t s_dirty_us;
static volatile bool s_last_ok;

static bool save_blob(void)
{
    line_params_t p;
    line_follow_get_params(&p);

    settings_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = SETTINGS_MAGIC;
    blob.version = SETTINGS_VERSION;
    blob.size = (uint16_t)sizeof(blob);
    blob.kp = p.kp;
    blob.ki = p.ki;
    blob.kd = p.kd;
    blob.threshold = p.threshold;
    blob.max_omega = p.max_omega;
    blob.black_high = p.black_high ? 1 : 0;
    blob.reverse = p.reverse ? 1 : 0;
    blob.accel = stepper_get_accel();
    chassis_get_speeds(&blob.chassis_sps, &blob.lift_sps);
    blob.proto = 0;
    blob.center[0] = lu9685_get_center(LU9685_CH_BASE);
    blob.center[1] = lu9685_get_center(LU9685_CH_TRAY);
    blob.center[2] = lu9685_get_center(LU9685_CH_GRIPPER);

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, SETTINGS_KEY, &blob, sizeof(blob));
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    if (handle != 0) {
        nvs_close(handle);
    }

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "saved: kp=%.2f kd=%.2f th=%.2f om=%.1f acc=%.0f",
                 blob.kp, blob.kd, blob.threshold, blob.max_omega, blob.accel);
    } else {
        ESP_LOGW(TAG, "save failed: %s", esp_err_to_name(err));
    }
    s_last_ok = (err == ESP_OK);
    return err == ESP_OK;
}

esp_err_t settings_save_now(void)
{
    if (s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(200)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    bool ok = save_blob();
    if (ok) {
        taskENTER_CRITICAL(&s_state_mux);
        s_dirty = false;
        taskEXIT_CRITICAL(&s_state_mux);
    }
    xSemaphoreGive(s_mutex);
    return ok ? ESP_OK : ESP_FAIL;
}

void settings_request_save(void)
{
    taskENTER_CRITICAL(&s_state_mux);
    s_dirty = true;
    s_dirty_us = esp_timer_get_time();
    taskEXIT_CRITICAL(&s_state_mux);
}

bool settings_last_save_ok(void)
{
    return s_last_ok;
}

static void apply_blob(const settings_blob_t *blob)
{
    line_params_t p;
    line_follow_get_params(&p);
    p.kp = blob->kp;
    p.ki = blob->ki;
    p.kd = blob->kd;
    p.threshold = blob->threshold;
    p.max_omega = blob->max_omega;
    p.black_high = blob->black_high != 0;
    p.reverse = blob->reverse != 0;
    line_follow_set_params(&p);      /* 内部会拒绝 NaN 并限幅 */

    stepper_set_accel(blob->accel);
    chassis_set_speeds(blob->chassis_sps, blob->lift_sps);

    if (blob->center[0] <= 180) {
        lu9685_set_center(LU9685_CH_BASE, blob->center[0]);
    }
    if (blob->center[1] <= 180) {
        lu9685_set_center(LU9685_CH_TRAY, blob->center[1]);
    }
    if (blob->center[2] <= 180) {
        lu9685_set_center(LU9685_CH_GRIPPER, blob->center[2]);
    }
}

static esp_err_t load_and_apply(void)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }
    settings_blob_t blob;
    size_t length = sizeof(blob);
    err = nvs_get_blob(handle, SETTINGS_KEY, &blob, &length);
    nvs_close(handle);

    if (err != ESP_OK) {
        return err;
    }
    if (length == sizeof(blob) && blob.magic == SETTINGS_MAGIC && blob.version == 1) {
        /* v1 的速度/加速度是整步单位，直接沿用会慢 16 倍。
           PID、阈值、极性、舵机校准与单位无关，保留；其余回落到新默认。 */
        apply_blob(&blob);
        stepper_set_accel(STEPPER_DEFAULT_ACCEL);
        chassis_set_speeds(CHASSIS_BASE_SPEED_DEFAULT, LIFT_SPEED_DEFAULT);
        ESP_LOGI(TAG, "migrated v1 tuning: PID kept, accel/speeds reset for 1/%d microstep",
                 WHEEL_MICROSTEP);
        return ESP_OK;
    }
    if (length != sizeof(blob) || blob.magic != SETTINGS_MAGIC ||
        blob.version != SETTINGS_VERSION) {
        ESP_LOGW(TAG, "saved blob ignored (len=%u ver=%u)", (unsigned)length,
                 (unsigned)blob.version);
        return ESP_ERR_INVALID_STATE;
    }
    apply_blob(&blob);
    ESP_LOGI(TAG, "loaded: kp=%.2f kd=%.2f th=%.2f om=%.1f acc=%.0f",
             blob.kp, blob.kd, blob.threshold, blob.max_omega, blob.accel);
    return ESP_OK;
}

static void settings_task(void *arg)
{
    (void)arg;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(500));
        bool dirty;
        int64_t since;
        taskENTER_CRITICAL(&s_state_mux);
        dirty = s_dirty;
        since = s_dirty_us;
        taskEXIT_CRITICAL(&s_state_mux);
        if (dirty && (esp_timer_get_time() - since) >= SETTINGS_DEBOUNCE_US) {
            settings_save_now();
        }
    }
}

esp_err_t settings_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = load_and_apply();
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "no saved tuning, using defaults (%s)", esp_err_to_name(err));
    }

    /* K230 翻转状态独立加载；阈值/ROI 固定在 K230 脚本顶部，不再下发。 */
    uint8_t flip_flags = 0;
    if (settings_load_k230_flip(&flip_flags) == ESP_OK) {
        k230_link_set_flip((flip_flags & 0x01) != 0, (flip_flags & 0x02) != 0);
    }

    BaseType_t ret = xTaskCreatePinnedToCore(settings_task, "settings", 4096,
                                             NULL, 2, NULL, 0);
    return (ret == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t settings_save_competition(const competition_config_t *config, bool confirmed)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    competition_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = COMP_SETTINGS_MAGIC;
    blob.version = COMP_SETTINGS_VERSION;
    blob.size = (uint16_t)sizeof(blob);
    blob.confirmed = confirmed ? 1 : 0;
    blob.config = *config;

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, SETTINGS_COMP_KEY, &blob, sizeof(blob));
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    if (handle != 0) {
        nvs_close(handle);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "saved arm config: bstow=%u bpick=%u btray=%u bplace=%u "
                      "gopen=%u gclose=%u zpick=%ld",
                 (unsigned)blob.config.manipulator.base_stow,
                 (unsigned)blob.config.manipulator.base_pick,
                 (unsigned)blob.config.manipulator.base_tray,
                 (unsigned)blob.config.manipulator.base_place,
                 (unsigned)blob.config.manipulator.gripper_open,
                 (unsigned)blob.config.manipulator.gripper_closed,
                 (long)blob.config.manipulator.z_ground_pick);
    } else {
        ESP_LOGW(TAG, "save arm config failed: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t settings_load_competition(competition_config_t *config, bool *confirmed)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }
    competition_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    size_t length = sizeof(blob);
    err = nvs_get_blob(handle, SETTINGS_COMP_KEY, &blob, &length);
    nvs_close(handle);
    if (err != ESP_OK) {
        return err;
    }
    /* v14 -> v15：新字段追加在 competition_config_t 末尾；旧 blob 较短，
       memset 已把新增字段清 0，因此旧行为回退到 source_enter_mm。 */
    const size_t v14_length = offsetof(competition_blob_t, config) +
                              offsetof(competition_config_t, source_side_mm);
    if (blob.magic == COMP_SETTINGS_MAGIC && blob.version == 14 &&
        length == v14_length) {
        blob.config.source_side_mm = 0;
        blob.config.source_forward_steps = 0;
        ESP_LOGI(TAG, "migrated arm config v14 -> v15 (legacy source fallback)");
    } else if (length != sizeof(blob) || blob.magic != COMP_SETTINGS_MAGIC ||
               blob.version != COMP_SETTINGS_VERSION) {
        ESP_LOGW(TAG, "arm config ignored (len=%u ver=%u)", (unsigned)length,
                 (unsigned)blob.version);
        return ESP_ERR_INVALID_STATE;
    }
    *config = blob.config;
    if (confirmed != NULL) {
        *confirmed = (blob.confirmed != 0);
    }
    ESP_LOGI(TAG, "loaded arm config: bstow=%u bpick=%u gopen=%u gclose=%u",
             (unsigned)config->manipulator.base_stow,
             (unsigned)config->manipulator.base_pick,
             (unsigned)config->manipulator.gripper_open,
             (unsigned)config->manipulator.gripper_closed);
    return ESP_OK;
}

esp_err_t settings_save_k230_vision(const k230_vision_config_t *cfg)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    k230_vision_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = K230VIS_MAGIC;
    blob.version = K230VIS_VERSION;
    blob.size = (uint16_t)sizeof(blob);
    blob.config = *cfg;

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, SETTINGS_K230VIS_KEY, &blob, sizeof(blob));
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    if (handle != 0) {
        nvs_close(handle);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "save k230 vision failed: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t settings_load_k230_vision(k230_vision_config_t *cfg)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }
    k230_vision_blob_t blob;
    size_t length = sizeof(blob);
    err = nvs_get_blob(handle, SETTINGS_K230VIS_KEY, &blob, &length);
    nvs_close(handle);
    if (err != ESP_OK) {
        return err;
    }
    if (length != sizeof(blob) || blob.magic != K230VIS_MAGIC ||
        blob.version != K230VIS_VERSION) {
        ESP_LOGW(TAG, "k230 vision blob ignored (len=%u ver=%u)",
                 (unsigned)length, (unsigned)blob.version);
        return ESP_ERR_INVALID_STATE;
    }
    *cfg = blob.config;
    ESP_LOGI(TAG, "loaded k230 vision: roi=(%u,%u,%u,%u) min_px=%u",
             (unsigned)cfg->material_roi[0], (unsigned)cfg->material_roi[1],
             (unsigned)cfg->material_roi[2], (unsigned)cfg->material_roi[3],
             (unsigned)cfg->material_min_pixels);
    return ESP_OK;
}

esp_err_t settings_save_k230_flip(uint8_t flags)
{
    k230_flip_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = K230FLIP_MAGIC;
    blob.version = K230FLIP_VERSION;
    blob.size = (uint16_t)sizeof(blob);
    blob.flags = flags & 0x03;

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, SETTINGS_K230FLIP_KEY, &blob, sizeof(blob));
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    if (handle != 0) {
        nvs_close(handle);
    }
    return err;
}

esp_err_t settings_load_k230_flip(uint8_t *flags)
{
    if (flags == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }
    k230_flip_blob_t blob;
    size_t length = sizeof(blob);
    err = nvs_get_blob(handle, SETTINGS_K230FLIP_KEY, &blob, &length);
    nvs_close(handle);
    if (err != ESP_OK) {
        return err;
    }
    if (length != sizeof(blob) || blob.magic != K230FLIP_MAGIC ||
        blob.version != K230FLIP_VERSION) {
        return ESP_ERR_INVALID_STATE;
    }
    *flags = blob.flags & 0x03;
    return ESP_OK;
}
