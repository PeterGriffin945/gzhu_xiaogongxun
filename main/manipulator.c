#include "manipulator.h"

#include <stddef.h>

#include "esp_timer.h"
#include "app_config.h"
#include "chassis.h"
#include "lu9685.h"
#include "stepper.h"

typedef enum {
    ACTION_BASE_STOW = 0,
    ACTION_BASE_PICK,
    ACTION_BASE_TRAY,
    ACTION_BASE_PLACE,
    ACTION_GRIPPER_OPEN,
    ACTION_GRIPPER_CLOSED,
    ACTION_Z_TRANSPORT,
    ACTION_Z_GROUND_PICK,
    ACTION_Z_TRAY,
    ACTION_Z_GROUND_PLACE,
} manipulator_action_t;

static const manipulator_action_t s_stow_script[] = {
    ACTION_GRIPPER_OPEN, ACTION_Z_TRANSPORT, ACTION_BASE_STOW,
};
static const manipulator_action_t s_pick_load_script[] = {
    /* 视觉对位完成后：先转到 0°、下降到工位下，再张开夹爪、夹紧 */
    ACTION_BASE_PICK, ACTION_Z_GROUND_PICK, ACTION_GRIPPER_OPEN,
    ACTION_GRIPPER_CLOSED, ACTION_Z_TRANSPORT, ACTION_BASE_TRAY,
    ACTION_Z_TRAY, ACTION_GRIPPER_OPEN, ACTION_Z_TRANSPORT, ACTION_BASE_STOW,
};
static const manipulator_action_t s_unload_place_script[] = {
    ACTION_BASE_TRAY, ACTION_Z_TRAY, ACTION_GRIPPER_CLOSED,
    ACTION_Z_TRANSPORT, ACTION_BASE_PLACE, ACTION_Z_GROUND_PLACE,
    ACTION_GRIPPER_OPEN, ACTION_Z_TRANSPORT, ACTION_BASE_STOW,
};
/* 人工定位前：保证夹爪张开、Z 在工位上、底座转到 0°（放料位） */
static const manipulator_action_t s_place_ready_script[] = {
    ACTION_GRIPPER_OPEN, ACTION_Z_TRANSPORT, ACTION_BASE_PLACE,
};
/* 摆放一个物料：托盘取料 → 0° → 降到“工位下” → 松开 → 回“工位上”；
   结束后停在 0°/运输位，不回收臂，便于人工再次定位后取下一个。 */
static const manipulator_action_t s_place_one_script[] = {
    ACTION_BASE_TRAY, ACTION_Z_TRAY, ACTION_GRIPPER_CLOSED,
    ACTION_Z_TRANSPORT, ACTION_BASE_PLACE, ACTION_Z_GROUND_PICK,
    ACTION_GRIPPER_OPEN, ACTION_Z_TRANSPORT,
};

static manipulator_config_t s_config;
static manipulator_status_t s_status;
static esp_err_t s_last_error;
static const manipulator_action_t *s_script;
static uint8_t s_script_length;
static uint8_t s_step;
static bool s_step_started;
static bool s_wait_servo;
static int64_t s_wait_until_ms;
static uint8_t s_wait_channel;
static uint16_t s_wait_settle_ms;
static int32_t s_z_target;
static uint8_t s_tray_slot;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

void manipulator_init(void)
{
    s_status = MANIPULATOR_IDLE;
    s_last_error = ESP_OK;
    s_tray_slot = 0;
}

void manipulator_set_tray_slot(uint8_t slot)
{
    if (slot < 3) {
        s_tray_slot = slot;
    }
}

void manipulator_configure(const manipulator_config_t *config)
{
    if (config == NULL || s_status == MANIPULATOR_RUNNING) {
        return;
    }
    s_config = *config;
    if (s_tray_slot >= 3) {
        s_tray_slot = 0;
    }

    /* CH0 底座、CH8 夹爪都是 MG996R 180° 位置舵机：
       写绝对角度 0~180° 即到位并保持，不需要速度角/行程时间。
       夹爪下限取标定的闭爪零位，所有命令（含自动流程）都会被夹紧到该值以上。 */
    float gmin = (float)s_config.gripper_min_deg;
    if (gmin >= 180.0f) {
        gmin = 179.0f;
    }
    lu9685_set_limits_deg(LU9685_CH_BASE, 0.0f, 180.0f);
    lu9685_set_limits_deg(LU9685_CH_GRIPPER, gmin, 180.0f);
}

esp_err_t manipulator_start(manipulator_operation_t operation)
{
    if (s_status == MANIPULATOR_RUNNING) {
        return ESP_ERR_INVALID_STATE;
    }
    switch (operation) {
        case MANIPULATOR_OP_STOW:
            s_script = s_stow_script;
            s_script_length = sizeof(s_stow_script) / sizeof(s_stow_script[0]);
            break;
        case MANIPULATOR_OP_PICK_AND_LOAD:
            s_script = s_pick_load_script;
            s_script_length = sizeof(s_pick_load_script) / sizeof(s_pick_load_script[0]);
            break;
        case MANIPULATOR_OP_UNLOAD_AND_PLACE:
            s_script = s_unload_place_script;
            s_script_length = sizeof(s_unload_place_script) / sizeof(s_unload_place_script[0]);
            break;
        case MANIPULATOR_OP_PLACE_READY:
            s_script = s_place_ready_script;
            s_script_length = sizeof(s_place_ready_script) / sizeof(s_place_ready_script[0]);
            break;
        case MANIPULATOR_OP_PLACE_ONE:
            s_script = s_place_one_script;
            s_script_length = sizeof(s_place_one_script) / sizeof(s_place_one_script[0]);
            break;
        default:
            return ESP_ERR_INVALID_ARG;
    }
    s_step = 0;
    s_step_started = false;
    s_wait_servo = false;
    s_last_error = ESP_OK;
    s_status = MANIPULATOR_RUNNING;
    return ESP_OK;
}

/* CH0 底座 / CH8 夹爪：同为 MG996R 180° 位置舵机，慢速缓动，
   等运动完成后再加稳定时间。 */
static esp_err_t start_servo(uint8_t channel, uint16_t angle, uint16_t settle_ms)
{
    esp_err_t err = lu9685_move_deg(channel, (float)angle);
    if (err == ESP_OK) {
        s_wait_servo = true;
        s_wait_channel = channel;
        s_wait_settle_ms = settle_ms;
        s_wait_until_ms = 0;
    }
    return err;
}

static esp_err_t start_action(manipulator_action_t action)
{
    s_wait_servo = false;
    switch (action) {
        case ACTION_BASE_STOW:
            return start_servo(LU9685_CH_BASE, s_config.base_stow,
                               s_config.base_settle_ms);
        case ACTION_BASE_PICK:
            return start_servo(LU9685_CH_BASE, s_config.base_pick,
                               s_config.base_settle_ms);
        case ACTION_BASE_TRAY:
            return start_servo(LU9685_CH_BASE, s_config.tray_angles[s_tray_slot],
                               s_config.base_settle_ms);
        case ACTION_BASE_PLACE:
            return start_servo(LU9685_CH_BASE, s_config.base_place,
                               s_config.base_settle_ms);
        case ACTION_GRIPPER_OPEN:
            return start_servo(LU9685_CH_GRIPPER, s_config.gripper_open,
                               s_config.gripper_settle_ms);
        case ACTION_GRIPPER_CLOSED:
            return start_servo(LU9685_CH_GRIPPER, s_config.gripper_closed,
                               s_config.gripper_settle_ms);
        case ACTION_Z_TRANSPORT:
            s_z_target = s_config.z_transport;
            break;
        case ACTION_Z_GROUND_PICK:
            s_z_target = s_config.z_ground_pick;
            break;
        case ACTION_Z_TRAY:
            s_z_target = s_config.z_tray;
            break;
        case ACTION_Z_GROUND_PLACE:
            s_z_target = s_config.z_ground_place;
            break;
        default:
            return ESP_ERR_INVALID_ARG;
    }
    return chassis_lift_move_to(s_z_target, s_config.lift_speed_sps);
}

static void advance_step(void)
{
    s_step++;
    s_step_started = false;
    s_wait_servo = false;
    if (s_step >= s_script_length) {
        s_status = MANIPULATOR_DONE;
    }
}

manipulator_status_t manipulator_update(void)
{
    if (s_status != MANIPULATOR_RUNNING) {
        return s_status;
    }
    if (!s_step_started) {
        esp_err_t err = start_action(s_script[s_step]);
        if (err != ESP_OK) {
            s_last_error = err;
            s_status = MANIPULATOR_ERROR;
            return s_status;
        }
        s_step_started = true;
    }

    if (s_wait_servo) {
        if (lu9685_pos_move_active(s_wait_channel)) {
            return s_status;
        }
        if (s_wait_until_ms == 0) {
            /* 缓动刚完成，开始计算稳定时间 */
            s_wait_until_ms = now_ms() + s_wait_settle_ms;
            return s_status;
        }
        if (now_ms() >= s_wait_until_ms) {
            advance_step();
        }
        return s_status;
    }

    if (chassis_lift_move_active()) {
        return s_status;
    }
    if (stepper_get_position(AXIS_LIFT) == s_z_target) {
        advance_step();
    } else if (stepper_get_move_status(AXIS_LIFT) != STEPPER_MOVE_RUNNING) {
        s_last_error = ESP_FAIL;
        s_status = MANIPULATOR_ERROR;
    }
    return s_status;
}

bool manipulator_busy(void)
{
    return s_status == MANIPULATOR_RUNNING;
}

void manipulator_clamp_z_targets(manipulator_config_t *m, int32_t lo, int32_t hi)
{
    if (m == NULL || lo >= hi) {
        return;
    }
    int32_t *targets[4] = {
        &m->z_transport,
        &m->z_ground_pick,
        &m->z_tray,
        &m->z_ground_place,
    };
    for (int i = 0; i < 4; ++i) {
        if (*targets[i] < lo) {
            *targets[i] = lo;
        } else if (*targets[i] > hi) {
            *targets[i] = hi;
        }
    }
}

void manipulator_abort(void)
{
    if (s_status == MANIPULATOR_RUNNING) {
        s_status = MANIPULATOR_IDLE;
    }
    s_step_started = false;
    s_wait_servo = false;
}
