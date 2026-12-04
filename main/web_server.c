#include "web_server.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "ads1115.h"
#include "app_config.h"
#include "chassis.h"
#include "competition.h"
#include "line_follow.h"
#include "lu9685.h"
#include "manipulator.h"
#include "mecanum.h"
#include "safety.h"
#include "settings.h"
#include "stepper.h"
#include "web_page.h"
#include "wifi_sta.h"

static const char *TAG = "http";

static bool query_value(httpd_req_t *req, const char *key, char *out, size_t out_len)
{
    size_t qlen = httpd_req_get_url_query_len(req);
    if (qlen == 0 || qlen >= 1024) {
        return false;
    }
    char query[1024];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK) {
        return false;
    }
    return httpd_query_key_value(query, key, out, out_len) == ESP_OK;
}

/* 严格解析：非法/非有限数值视为“参数无效”，避免 NaN/Inf 污染控制状态，
   也避免 atoi("abc")==0 被当成合法指令执行。 */
static bool query_float(httpd_req_t *req, const char *key, float *out)
{
    char val[32];
    if (!query_value(req, key, val, sizeof(val))) {
        return false;
    }
    errno = 0;
    char *end = NULL;
    float value = strtof(val, &end);
    if (end == val || *end != '\0' || errno == ERANGE || !isfinite(value)) {
        return false;
    }
    *out = value;
    return true;
}

static bool query_int(httpd_req_t *req, const char *key, int *out)
{
    char val[32];
    if (!query_value(req, key, val, sizeof(val))) {
        return false;
    }
    errno = 0;
    char *end = NULL;
    long value = strtol(val, &end, 10);
    if (end == val || *end != '\0' || errno == ERANGE ||
        value < INT_MIN || value > INT_MAX) {
        return false;
    }
    *out = (int)value;
    return true;
}

static esp_err_t send_ok(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, "{\"ok\":1}");
}

static esp_err_t send_err(httpd_req_t *req, const char *msg)
{
    httpd_resp_set_status(req, "400 Bad Request");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, msg);
}

/* 统一 JSON 响应头；len 为 -1 时按 NUL 结尾发送。 */
static esp_err_t send_json(httpd_req_t *req, const char *body, int len)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, len);
}

/* 急停锁存期间所有运动类命令一律拒绝，必须显式解除 */
static bool safety_blocked(httpd_req_t *req)
{
    if (!safety_is_stopped()) {
        return false;
    }
    httpd_resp_set_status(req, "423 Locked");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":0,\"msg\":\"emergency stop active\"}");
    return true;
}

static bool manual_allowed_common(httpd_req_t *req, bool allow_debug)
{
    if (safety_blocked(req)) {
        return false;
    }
    if (!competition_auto_active() ||
        (allow_debug && competition_debug_paused())) {
        return true;
    }
    httpd_resp_set_status(req, "409 Conflict");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":0,\"msg\":\"automatic mission owns actuators\"}");
    return false;
}

static bool manual_allowed(httpd_req_t *req)
{
    return manual_allowed_common(req, false);
}

/* 调试暂停期间允许人工接管底盘/升降/舵机；其余自动流程仍独占执行器 */
static bool manual_allowed_or_debug(httpd_req_t *req)
{
    return manual_allowed_common(req, true);
}

static esp_err_t index_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=60");
    return httpd_resp_send(req, WEB_INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t favicon_handler(httpd_req_t *req)
{
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t status_handler(httpd_req_t *req)
{
    chassis_status_t st = { 0 };
    line_params_t p;
    float v[LINE_SENSOR_COUNT] = { 0 };
    uint32_t seq = 0;
    int black[LINE_SENSOR_COUNT] = { 0 };
    chassis_get_status(&st);
    line_follow_get_params(&p);
    ads1115_get_latest(v, &seq);
    uint8_t black_mask = line_follow_black_mask(v);
    for (int i = 0; i < LINE_SENSOR_COUNT; ++i) {
        black[i] = (black_mask >> i) & 0x01;
    }
    float chassis_sps = 0.0f, lift_sps = 0.0f;
    chassis_get_speeds(&chassis_sps, &lift_sps);

    char buf[1600];
    int n = snprintf(buf, sizeof(buf),
        "{\"mode\":%d,\"vx\":%.2f,\"vy\":%.2f,\"w\":%.2f,"
        "\"en\":[%d,%d],\"th\":%.2f,\"inv\":%d,\"rev\":%d,"
        "\"kp\":%.2f,\"ki\":%.2f,\"kd\":%.2f,\"base\":%.2f,\"om\":%.1f,\"acc\":%.0f,"
        "\"cs\":%.0f,\"lsp\":%.0f,"
        "\"v\":[%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f],"
        "\"b\":[%d,%d,%d,%d,%d,%d,%d,%d],"
        "\"srv\":[%.0f,%d,%.0f],\"srv_ok\":%d,\"ctr\":[%d,%d,%d],"
        "\"lift\":%.0f,\"err\":%.2f,\"ls\":%d,\"zpos\":%" PRId32 ",\"zmove\":%d,"
        "\"ws\":[%" PRId32 ",%" PRId32 ",%" PRId32 ",%" PRId32 "],"
        "\"seq\":%" PRIu32 ",\"estop\":%d,\"wifi\":%d,\"tmoving\":%d,\"ip\":\"%s\"}",
        (int)st.mode, st.vx, st.vy, st.omega,
        stepper_chassis_enabled() ? 1 : 0, stepper_lift_enabled() ? 1 : 0,
        p.threshold, p.black_high ? 1 : 0, p.reverse ? 1 : 0,
        p.kp, p.ki, p.kd, p.base_speed, p.max_omega, stepper_get_accel(),
        chassis_sps, lift_sps,
        v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7],
        black[0], black[1], black[2], black[3], black[4], black[5], black[6], black[7],
        (double)lu9685_get_pos_deg(LU9685_CH_BASE), lu9685_get_angle(LU9685_CH_TRAY),
        (double)lu9685_get_pos_deg(LU9685_CH_GRIPPER), lu9685_available() ? 1 : 0,
        lu9685_get_center(LU9685_CH_BASE),
        lu9685_get_center(LU9685_CH_TRAY), lu9685_get_center(LU9685_CH_GRIPPER),
        st.lift_sps, st.line_error, st.line_seen ? 1 : 0,
        stepper_get_position(AXIS_LIFT), stepper_move_active(AXIS_LIFT) ? 1 : 0,
        st.wheel_steps[0], st.wheel_steps[1], st.wheel_steps[2], st.wheel_steps[3],
        seq, safety_is_stopped() ? 1 : 0,
        wifi_sta_connected() ? 1 : 0, chassis_translation_active() ? 1 : 0,
        wifi_sta_ip());
    if (n < 0 || n >= (int)sizeof(buf)) {
        return httpd_resp_send_500(req);
    }
    return send_json(req, buf, n);
}

static esp_err_t move_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    float vx = 0.0f, vy = 0.0f, w = 0.0f;
    query_float(req, "vx", &vx);
    query_float(req, "vy", &vy);
    query_float(req, "w", &w);
    /* 自动流程（含调试暂停）期间不再由 /api/move 切模式：
       暂停时底盘已是 MANUAL，跨线时处于 POSITION，切模式会取消定步。
       非比赛状态下仍保持“一给速度就回手动”的旧行为。 */
    if (!competition_auto_active() && (vx != 0.0f || vy != 0.0f || w != 0.0f) &&
        chassis_get_mode() != CHASSIS_MODE_MANUAL) {
        chassis_set_mode(CHASSIS_MODE_MANUAL);
    }
    chassis_set_velocity(vx, vy, w);
    return send_ok(req);
}

static esp_err_t mode_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    int m = 0;
    if (!query_int(req, "m", &m) || (m != 0 && m != 1)) {
        return send_err(req, "{\"ok\":0,\"msg\":\"m=0|1 required\"}");
    }
    chassis_set_mode(m ? CHASSIS_MODE_LINE : CHASSIS_MODE_MANUAL);
    return send_ok(req);
}

static esp_err_t enable_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    int ch = -1, lf = -1;
    bool has_ch = query_int(req, "chassis", &ch);
    bool has_lf = query_int(req, "lift", &lf);
    if (!has_ch && !has_lf) {
        return send_err(req, "{\"ok\":0,\"msg\":\"chassis/lift required\"}");
    }
    if (has_ch) {
        stepper_set_chassis_enable(ch != 0);
    }
    if (has_lf) {
        stepper_set_lift_enable(lf != 0);
    }
    return send_ok(req);
}

static esp_err_t lift_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    float v = 0.0f;
    if (!query_float(req, "v", &v)) {
        return send_err(req, "{\"ok\":0,\"msg\":\"v required\"}");
    }
    chassis_lift_jog(v);
    return send_ok(req);
}

static esp_err_t lift_step_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    int steps = 0;
    if (!query_int(req, "steps", &steps) || steps == 0 ||
        steps > 200000 || steps < -200000) {
        return send_err(req, "{\"ok\":0,\"msg\":\"steps required (±1..200000)\"}");
    }
    if (!chassis_lift_idle()) {
        return send_err(req, "{\"ok\":0,\"msg\":\"升降正在运动\"}");
    }
    float cs = 0.0f, ls = 0.0f;
    chassis_get_speeds(&cs, &ls);
    int32_t target = stepper_get_position(AXIS_LIFT) + steps;
    /* 手动/标定/示教：允许越过当前软限位；比赛内部动作仍走带限位的接口 */
    esp_err_t err = chassis_lift_move_to_unbounded(target, ls);
    return (err == ESP_OK) ? send_ok(req) : send_err(req, "{\"ok\":0,\"msg\":\"升降移动失败\"}");
}

/* 绝对目标 Z：由固件用“实际当前位置”计算差值，避免网页旧 zpos 造成相对步数算错。 */
static esp_err_t lift_to_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    int z = 0;
    if (!query_int(req, "z", &z) || z > 2000000 || z < -2000000) {
        return send_err(req, "{\"ok\":0,\"msg\":\"z required (±2000000)\"}");
    }
    if (!chassis_lift_idle()) {
        return send_err(req, "{\"ok\":0,\"msg\":\"升降正在运动\"}");
    }
    float cs = 0.0f, ls = 0.0f;
    chassis_get_speeds(&cs, &ls);
    esp_err_t err = chassis_lift_move_to_unbounded((int32_t)z, ls);
    return (err == ESP_OK) ? send_ok(req)
                           : send_err(req, "{\"ok\":0,\"msg\":\"升降移动失败\"}");
}

/* 手动/标定：按 mm 做一次开环平移（dx 右、dy 前），先右后前由网页分两次调用。 */
static esp_err_t translate_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    float dx = 0.0f, dy = 0.0f;
    bool has_dx = query_float(req, "dx", &dx);
    bool has_dy = query_float(req, "dy", &dy);
    if ((!has_dx && !has_dy) || (!isfinite(dx) || !isfinite(dy)) ||
        (fabsf(dx) < 0.01f && fabsf(dy) < 0.01f)) {
        return send_err(req, "{\"ok\":0,\"msg\":\"dx/dy required\"}");
    }
    competition_config_t cfg;
    competition_get_config(&cfg);
    esp_err_t err = chassis_start_translation(dx, dy, cfg.align_speed_sps);
    return (err == ESP_OK) ? send_ok(req)
                           : send_err(req, "{\"ok\":0,\"msg\":\"平移失败（正在运动/急停）\"}");
}

static esp_err_t servo_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    int ch = 0, a = 90;
    if (!query_int(req, "ch", &ch) || !query_int(req, "a", &a) || ch < 0 || ch >= 16) {
        return send_err(req, "{\"ok\":0,\"msg\":\"valid ch & a required\"}");
    }
    if (!lu9685_available()) {
        return send_err(req, "{\"ok\":0,\"msg\":\"LU9685 offline\"}");
    }
    /* CH0 底座 / CH8 夹爪：180° 位置舵机，直接写绝对角度 0~180° 并保持。 */
    esp_err_t err;
    if (ch == LU9685_CH_BASE || ch == LU9685_CH_GRIPPER) {
        if (a < 0) {
            a = 0;
        } else if (a > 180) {
            a = 180;
        }
        err = lu9685_move_deg((uint8_t)ch, (float)a);
    } else {
        /* CH4 物料盘是连续舵机，请走盘位/点动命令。 */
        return send_err(req, "{\"ok\":0,\"msg\":\"continuous servo: use pulse/tray commands\"}");
    }
    return (err == ESP_OK) ? send_ok(req) : send_err(req, "{\"ok\":0,\"msg\":\"servo write failed or out of limits\"}");
}

static esp_err_t servo_pulse_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    int ch = -1, angle = 90, dur_ms = 0, stop = -1;
    if (!query_int(req, "ch", &ch) || !query_int(req, "speed_angle", &angle) ||
        !query_int(req, "duration_ms", &dur_ms) || ch < 0 || ch >= 16 || dur_ms < 0) {
        return send_err(req, "{\"ok\":0,\"msg\":\"invalid pulse arguments\"}");
    }
    query_int(req, "stop", &stop);
    if (angle < 0) {
        angle = 0;
    } else if (angle > 180) {
        angle = 180;
    }
    if (stop > 180) {
        stop = 180;
    }
    esp_err_t err = lu9685_pulse_start((uint8_t)ch, (uint8_t)angle, (uint32_t)dur_ms, stop);
    return (err == ESP_OK) ? send_ok(req) : send_err(req, "{\"ok\":0,\"msg\":\"pulse unavailable\"}");
}

static esp_err_t servo_stop_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    int ch = -1;
    if (!query_int(req, "ch", &ch) || ch < 0 || ch >= 16) {
        return send_err(req, "{\"ok\":0,\"msg\":\"ch required\"}");
    }
    /* 连续舵机：取消定时并写回中位（停转）；位置舵机：无动作，返回 OK */
    esp_err_t err = lu9685_pulse_cancel((uint8_t)ch);
    return (err == ESP_OK) ? send_ok(req) : send_err(req, "{\"ok\":0,\"msg\":\"servo stop failed\"}");
}

static esp_err_t servo_center_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    int ch = -1, a = 90;
    if (!query_int(req, "ch", &ch) || !query_int(req, "a", &a) || ch < 0 || ch >= 16) {
        return send_err(req, "{\"ok\":0,\"msg\":\"ch & a required\"}");
    }
    if (a < 0) {
        a = 0;
    } else if (a > 180) {
        a = 180;
    }
    lu9685_set_center((uint8_t)ch, (uint8_t)a);
    settings_request_save();
    return send_ok(req);
}

static esp_err_t speed_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    float cs = 0.0f, ls = 0.0f, value = 0.0f;
    chassis_get_speeds(&cs, &ls);
    bool has_cs = query_float(req, "chassis", &value);
    if (has_cs) {
        cs = value;
    }
    bool has_ls = query_float(req, "lift", &value);
    if (has_ls) {
        ls = value;
    }
    if (!has_cs && !has_ls) {
        return send_err(req, "{\"ok\":0,\"msg\":\"chassis/lift required\"}");
    }
    chassis_set_speeds(cs, ls);
    settings_request_save();
    return send_ok(req);
}

static esp_err_t thresh_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    float th = 0.0f;
    if (!query_float(req, "th", &th) && !query_float(req, "v", &th)) {
        return send_err(req, "{\"ok\":0,\"msg\":\"th required\"}");
    }
    line_params_t p;
    line_follow_get_params(&p);
    p.threshold = th;
    line_follow_set_params(&p);
    settings_request_save();
    return send_ok(req);
}

static esp_err_t line_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    line_params_t p;
    line_follow_get_params(&p);
    float f;
    int i;
    if (query_float(req, "th", &f)) p.threshold = f;
    if (query_int(req, "inv", &i)) p.black_high = (i != 0);
    if (query_int(req, "rev", &i)) p.reverse = (i != 0);
    if (query_float(req, "kp", &f)) p.kp = f;
    if (query_float(req, "ki", &f)) p.ki = f;
    if (query_float(req, "kd", &f)) p.kd = f;
    if (query_float(req, "base", &f)) {
        p.base_speed = f;
        float cs = 0.0f, ls = 0.0f;
        chassis_get_speeds(&cs, &ls);
        chassis_set_speeds((float)mecanum_mps_to_steps(f), ls);
    }
    if (query_float(req, "om", &f)) p.max_omega = f;
    if (query_float(req, "accel", &f)) stepper_set_accel(f);
    line_follow_set_params(&p);
    settings_request_save();
    return send_ok(req);
}

static esp_err_t stop_handler(httpd_req_t *req)
{
    /* 平滑停车 + 中止比赛（不锁存，可立即继续手动操作） */
    lu9685_pulse_stop_all();
    competition_abort(COMPETITION_ERROR_MANUAL_STOP);
    return send_ok(req);
}

static esp_err_t estop_handler(httpd_req_t *req)
{
    safety_emergency_stop();
    return send_ok(req);
}

static esp_err_t estop_clear_handler(httpd_req_t *req)
{
    safety_clear();
    return send_ok(req);
}

static esp_err_t settings_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    int save = 0;
    if (!query_int(req, "save", &save) || save == 0) {
        return send_err(req, "{\"ok\":0,\"msg\":\"save=1 required\"}");
    }
    esp_err_t err = settings_save_now();
    return (err == ESP_OK) ? send_ok(req)
                           : send_err(req, "{\"ok\":0,\"msg\":\"save failed\"}");
}

static esp_err_t competition_status_handler(httpd_req_t *req)
{
    competition_status_t st = { 0 };
    competition_config_t cfg = { 0 };
    competition_get_status(&st);
    competition_get_config(&cfg);

    /* 物料/靶环相对画面中心的偏差 → 小车该往哪边移动多少（文本提示用）。
       像素→毫米比例见 app_config.h 的 VISION_MM_PER_PX。 */
    int target_cx = (st.vision.mode == VISION_MODE_RING) ? cfg.ring_target_cx
                                                         : cfg.material_target_cx;
    int target_cy = (st.vision.mode == VISION_MODE_RING) ? cfg.ring_target_cy
                                                         : cfg.material_target_cy;
    int aim_dx = 0, aim_dy = 0, aim_aligned = 0;
    float aim_mmx = 0.0f, aim_mmy = 0.0f, aim_dist = 0.0f;
    if (st.vision.detected) {
        aim_dx = (int)st.vision.cx - target_cx;
        aim_dy = (int)st.vision.cy - target_cy;
        aim_aligned = (abs(aim_dx) <= cfg.vision_tolerance_px &&
                       abs(aim_dy) <= cfg.vision_tolerance_px) ? 1 : 0;
        aim_mmx = (float)aim_dx * VISION_MM_PER_PX * (float)cfg.vision_x_sign;
        aim_mmy = (float)aim_dy * VISION_MM_PER_PX * (float)cfg.vision_y_sign;
        aim_dist = sqrtf(aim_mmx * aim_mmx + aim_mmy * aim_mmy);
    }

    float odom_x = 0.0f, odom_y = 0.0f;
    chassis_get_odometry(&odom_x, &odom_y);

    char buf[4096];
    int n = snprintf(buf, sizeof(buf),
        "{\"ok\":1,\"state\":\"%s\",\"error\":\"%s\",\"running\":%d,\"dmode\":%d,"
        "\"dbg\":%d,\"cross\":%d,\"pk\":%d,\"odom\":{\"x\":%.0f,\"y\":%.0f},"
        "\"cfgok\":%d,\"zok\":%d,\"picked\":%d,\"placed\":%d,\"batch\":%d,\"place_batch\":%d,\"align\":%d,"
        "\"color\":%d,\"required\":%d,\"zpos\":%" PRId32 ",\"state_ms\":%" PRId64 ",\"run_ms\":%" PRId64 ","
        "\"tray\":{\"zero\":%d,\"slot\":%d,\"target\":%d,\"motion\":%d,\"speed\":%d,\"ms\":%" PRIu32 ",\"colors\":[%d,%d,%d]},"
        "\"link\":{\"online\":%d,\"mode\":%d,\"ack\":%d,\"frames\":%" PRIu32 "},"
        "\"flip\":{\"hm\":%d,\"vm\":%d},"
        "\"vision\":{\"mode\":%d,\"color\":%d,\"detected\":%d,\"stable\":%d,\"inside\":%d,\"cx\":%d,\"cy\":%d,\"area\":%d,\"conf\":%d,\"age\":%" PRId64 "},"
        "\"aim\":{\"dx\":%d,\"dy\":%d,\"mmx\":%.1f,\"mmy\":%.1f,\"dist\":%.1f,\"aligned\":%d,\"tol\":%d},"
        "\"cfg\":{\"ztrans\":%" PRId32 ",\"zpick\":%" PRId32 ",\"ztray\":%" PRId32 ",\"zplace\":%" PRId32 ",\"zmin\":%" PRId32 ",\"zmax\":%" PRId32 ","
        "\"bstow\":%d,\"bpick\":%d,\"btray\":%d,\"bplace\":%d,\"gopen\":%d,\"gclose\":%d,\"gzmin\":%d,"
        "\"tray0\":%d,\"tray1\":%d,\"tray2\":%d,"
        "\"bms\":%d,\"gms\":%d,\"lsps\":%.1f,\"mcx\":%d,\"mcy\":%d,\"rcx\":%d,\"rcy\":%d,"
        "\"tol\":%d,\"minconf\":%d,\"maxiter\":%d,\"xsign\":%d,\"ysign\":%d,\"nudge\":%.2f,\"asps\":%.1f,"
        "\"tspeed\":%d,\"tms\":%" PRIu32 ",\"tsoft\":%" PRIu32 ","
        "\"tvspd\":%d,\"tvms60\":%" PRIu32 ",\"tvstepms\":%" PRIu32 ","
        "\"senter\":%" PRId32 ",\"sstep\":%" PRId32 ",\"sexit\":%" PRId32 ","
        "\"sside\":%" PRId32 ",\"sfwd\":%" PRId32 ","
        "\"tenter\":%" PRId32 ",\"tstep\":%" PRId32 ","
        "\"tvis\":%d,\"tcx\":%d,\"tcy\":%d,\"ttol\":%d,\"tstepms\":%d,\"tmax\":%d,\"tdir\":%d,"
        "\"sblack\":%d,\"sconfirm\":%d,\"sclear\":%d,\"srearm\":%d,\"sinterval\":%" PRIu32 ","
        "\"signore\":%" PRId32 "}}",
        competition_state_name(st.state), competition_error_name(st.error), st.running ? 1 : 0,
        st.debug_mode ? 1 : 0,
        st.debug_paused ? 1 : 0, st.resume_crossing ? 1 : 0, st.pause_kind,
        odom_x, odom_y,
        st.config_confirmed ? 1 : 0, st.z_zero_valid ? 1 : 0, st.picked_count, st.placed_count,
        st.batch_picks, st.batch_places, st.align_iterations, st.current_color, st.required_color, st.z_position,
        st.state_elapsed_ms, st.run_elapsed_ms,
        st.tray.zero_valid ? 1 : 0, st.tray.current_slot, st.tray.target_slot,
        st.tray.motion, st.tray.speed_angle, st.tray.index_duration_ms,
        st.tray.colors[0], st.tray.colors[1], st.tray.colors[2],
        k230_link_online() ? 1 : 0,
        st.link.requested_mode, st.link.ack_mode, st.link.valid_frames,
        (st.link.flip_flags & 0x01) ? 1 : 0,
        (st.link.flip_flags & 0x02) ? 1 : 0,
        st.vision.mode, st.vision.color, st.vision.detected ? 1 : 0, st.vision.stable ? 1 : 0,
        st.vision.inside ? 1 : 0,
        st.vision.cx, st.vision.cy, st.vision.area, st.vision.confidence,
        st.vision.received_ms > 0 ? esp_timer_get_time() / 1000 - st.vision.received_ms : -1,
        aim_dx, aim_dy, aim_mmx, aim_mmy, aim_dist, aim_aligned, cfg.vision_tolerance_px,
        cfg.manipulator.z_transport,
        cfg.manipulator.z_ground_pick, cfg.manipulator.z_tray, cfg.manipulator.z_ground_place,
        cfg.manipulator.z_min, cfg.manipulator.z_max,
        cfg.manipulator.base_stow, cfg.manipulator.base_pick,
        cfg.manipulator.base_tray, cfg.manipulator.base_place, cfg.manipulator.gripper_open,
        cfg.manipulator.gripper_closed, cfg.manipulator.gripper_min_deg,
        cfg.manipulator.tray_angles[0], cfg.manipulator.tray_angles[1],
        cfg.manipulator.tray_angles[2],
        cfg.manipulator.base_settle_ms,
        cfg.manipulator.gripper_settle_ms, cfg.manipulator.lift_speed_sps,
        cfg.material_target_cx, cfg.material_target_cy, cfg.ring_target_cx, cfg.ring_target_cy,
        cfg.vision_tolerance_px, cfg.vision_min_confidence, cfg.max_align_iterations,
        cfg.vision_x_sign, cfg.vision_y_sign, cfg.align_nudge_mm, cfg.align_speed_sps,
        cfg.tray_speed_angle, cfg.tray_index_ms, cfg.tray_soft_ms,
        cfg.tray_vision_speed, cfg.tray_vision_ms60, cfg.tray_vision_step_ms,
        cfg.source_enter_mm, cfg.source_step_mm, cfg.source_exit_mm,
        cfg.source_side_mm, cfg.source_forward_mm,
        cfg.target_enter_mm, cfg.target_step_mm,
        cfg.tray_vision_enable ? 1 : 0, cfg.tray_target_cx, cfg.tray_target_cy,
        cfg.tray_tolerance_px, cfg.tray_step_ms, cfg.tray_max_steps,
        cfg.tray_dir_sign, cfg.station.min_black,
        cfg.station.confirm_frames, cfg.station.clear_max_black, cfg.station.rearm_frames,
        cfg.station.min_interval_ms, cfg.station_ignore_mm);
    if (n < 0 || n >= (int)sizeof(buf)) {
        return httpd_resp_send_500(req);
    }
    return send_json(req, buf, n);
}

static esp_err_t competition_command_handler(httpd_req_t *req)
{
    char command[24];
    if (!query_value(req, "cmd", command, sizeof(command)) &&
        !query_value(req, "action", command, sizeof(command))) {
        return send_err(req, "{\"ok\":0,\"msg\":\"cmd required\"}");
    }
    esp_err_t err = ESP_OK;
    if (strcmp(command, "start") == 0) {
        err = competition_start();
        if (err == ESP_ERR_INVALID_STATE) {
            return send_err(req, "{\"ok\":0,\"msg\":\"启动失败：流程正在运行或急停未解除\"}");
        }
    } else if (strcmp(command, "pick_once") == 0) {
        err = competition_pick_once();
        if (err == ESP_ERR_INVALID_STATE) {
            return send_err(req, "{\"ok\":0,\"msg\":\"一键抓取失败：K230 未在线，或急停未解除/流程正在运行\"}");
        }
    } else if (strcmp(command, "pick_two") == 0) {
        err = competition_pick_two();
        if (err == ESP_ERR_INVALID_STATE) {
            return send_err(req, "{\"ok\":0,\"msg\":\"一键抓取两件失败：K230 未在线，或急停未解除/流程正在运行\"}");
        }
    } else if (strcmp(command, "place_start") == 0) {
        err = competition_place_start();
        if (err == ESP_ERR_INVALID_STATE) {
            return send_err(req, "{\"ok\":0,\"msg\":\"摆放失败：K230 未在线，或急停未解除/已有流程在运行\"}");
        }
    } else if (strcmp(command, "abort") == 0) {
        competition_abort(COMPETITION_ERROR_MANUAL_STOP);
    } else if (strcmp(command, "z_zero") == 0) {
        err = competition_set_z_zero();
    } else if (strcmp(command, "confirm") == 0) {
        err = competition_confirm_config();
        if (err == ESP_OK) {
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            settings_save_competition(&cfg, true);
        }
    } else if (strcmp(command, "resume") == 0 || strcmp(command, "skip") == 0) {
        err = competition_debug_resume();
    } else if (strcmp(command, "execute") == 0) {
        err = competition_debug_execute();
        if (err == ESP_ERR_INVALID_STATE) {
            return send_err(req, "{\"ok\":0,\"msg\":\"请先停止底盘/升降/物料盘再执行\"}");
        }
    } else if (strcmp(command, "debug") == 0) {
        int on = 0;
        if (!query_int(req, "on", &on)) {
            return send_err(req, "{\"ok\":0,\"msg\":\"on=0|1 required\"}");
        }
        err = competition_set_debug_mode(on != 0);
    } else if (strcmp(command, "vision") == 0) {
        err = competition_debug_vision();
    } else if (strcmp(command, "odom_reset") == 0) {
        chassis_reset_odometry();
    } else if (strcmp(command, "step_from_odom") == 0) {
        /* 盲走间距标定：在 1 号物料处里程清零，手动遥控到 2 号物料处，
           把当前里程 Y（mm）记录为 source_step_mm 并写入 NVS。 */
        if (!manual_allowed_or_debug(req)) {
            return ESP_OK;
        }
        float ox = 0.0f, oy = 0.0f;
        chassis_get_odometry(&ox, &oy);
        int32_t mm = (int32_t)lroundf(oy);
        if (mm == 0) {
            return send_err(req, "{\"ok\":0,\"msg\":\"里程 Y 为 0：请先清零，再手动移动到下一个物料处\"}");
        }
        competition_config_t cfg = { 0 };
        competition_get_config(&cfg);
        cfg.source_step_mm = mm;
        competition_status_t st = { 0 };
        competition_get_status(&st);
        err = competition_set_config(&cfg, st.config_confirmed);
        if (err == ESP_OK) {
            settings_save_competition(&cfg, st.config_confirmed);
        } else {
            return send_err(req, "{\"ok\":0,\"msg\":\"记录失败：请先停止自动流程/物料盘\"}");
        }
        char sbuf[96];
        int sn = snprintf(sbuf, sizeof(sbuf),
                          "{\"ok\":1,\"sstep\":%" PRId32 ",\"odom_y\":%.1f}", mm, oy);
        return send_json(req, sbuf, sn);
    } else {
        /* 调试暂停时也允许人工转盘选槽，方便靶环站放置取料 */
        if (!manual_allowed_or_debug(req)) {
            return ESP_OK;
        }
        if (strcmp(command, "reticle") == 0) {
            /* 网页实时调 K230 准星：x/y 为画面像素，size 为区域半宽（也是 ESP 容差）。
               save=0 用于 A/D 连续微调，只改内存并立即下发，不写 NVS。 */
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            int v;
            if (query_int(req, "x", &v)) {
                cfg.material_target_cx = (uint16_t)(v < 0 ? 0 : (v > 639 ? 639 : v));
            }
            if (query_int(req, "y", &v)) {
                cfg.material_target_cy = (uint16_t)(v < 0 ? 0 : (v > 479 ? 479 : v));
            }
            if (query_int(req, "size", &v)) {
                cfg.vision_tolerance_px = (uint16_t)(v < 1 ? 1 : (v > 100 ? 100 : v));
            }
            int save = 1;
            (void)query_int(req, "save", &save);
            competition_status_t st = { 0 };
            competition_get_status(&st);
            err = competition_set_config(&cfg, st.config_confirmed);
            if (err == ESP_OK) {
                if (save != 0) {
                    settings_save_competition(&cfg, st.config_confirmed);
                }
                k230_link_set_target(cfg.material_target_cx,
                                     cfg.material_target_cy,
                                     cfg.vision_tolerance_px);
            }
            return (err == ESP_OK) ? send_ok(req)
                                   : send_err(req, "{\"ok\":0,\"msg\":\"reticle rejected\"}");
        } else if (strcmp(command, "tray_angles") == 0) {
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            int v;
            if (query_int(req, "tray0", &v)) {
                cfg.manipulator.tray_angles[0] = (uint16_t)v;
            }
            if (query_int(req, "tray1", &v)) {
                cfg.manipulator.tray_angles[1] = (uint16_t)v;
            }
            if (query_int(req, "tray2", &v)) {
                cfg.manipulator.tray_angles[2] = (uint16_t)v;
            }
            competition_status_t st = { 0 };
            competition_get_status(&st);
            err = competition_set_config(&cfg, st.config_confirmed);
            if (err != ESP_OK) {
                return send_err(req, "{\"ok\":0,\"msg\":\"角度必须在 0~180，且当前不能处于自动流程\"}");
            }
            settings_save_competition(&cfg, st.config_confirmed);
            char abuf[96];
            int an = snprintf(abuf, sizeof(abuf),
                              "{\"ok\":1,\"tray0\":%u,\"tray1\":%u,\"tray2\":%u}",
                              (unsigned)cfg.manipulator.tray_angles[0],
                              (unsigned)cfg.manipulator.tray_angles[1],
                              (unsigned)cfg.manipulator.tray_angles[2]);
            return send_json(req, abuf, an);
        } else if (strcmp(command, "tray_vision_cfg") == 0) {
            /* 单独保存视觉对中速度角/时间，保留标定确认状态 */
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            int v;
            if (query_int(req, "tvspd", &v)) {
                cfg.tray_vision_speed = (uint8_t)v;
            }
            if (query_int(req, "tvms60", &v)) {
                cfg.tray_vision_ms60 = (uint32_t)v;
            }
            if (query_int(req, "tvstepms", &v)) {
                cfg.tray_vision_step_ms = (uint32_t)v;
            }
            competition_status_t st = { 0 };
            competition_get_status(&st);
            err = competition_set_config(&cfg, st.config_confirmed);
            if (err == ESP_OK) {
                settings_save_competition(&cfg, st.config_confirmed);
            }
        } else if (strcmp(command, "tray_vision") == 0) {
            /* 切换“视觉辅助物料盘定位”，保留当前标定确认状态 */
            int on = 0;
            if (!query_int(req, "on", &on)) {
                err = ESP_ERR_INVALID_ARG;
            } else {
                competition_config_t cfg = { 0 };
                competition_get_config(&cfg);
                cfg.tray_vision_enable = (on != 0) ? 1 : 0;
                competition_status_t st = { 0 };
                competition_get_status(&st);
                err = competition_set_config(&cfg, st.config_confirmed);
                if (err == ESP_OK) {
                    settings_save_competition(&cfg, st.config_confirmed);
                }
            }
        } else if (strcmp(command, "z_reset") == 0) {
            esp_err_t cerr = competition_reset_z_limits();
            if (cerr != ESP_OK) {
                return send_err(req, "{\"ok\":0,\"msg\":\"复位失败：请先停止自动流程\"}");
            }
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            char rbuf[160];
            int rn = snprintf(rbuf, sizeof(rbuf),
                              "{\"ok\":1,\"zmin\":%" PRId32 ",\"zmax\":%" PRId32
                              ",\"zpick\":%" PRId32 ",\"ztray\":%" PRId32
                              ",\"zplace\":%" PRId32 "}",
                              cfg.manipulator.z_min, cfg.manipulator.z_max,
                              cfg.manipulator.z_ground_pick, cfg.manipulator.z_tray,
                              cfg.manipulator.z_ground_place);
            return send_json(req, rbuf, rn);
        } else if (strcmp(command, "z_set_min") == 0 || strcmp(command, "z_set_max") == 0) {
            /* 限位优先级最高：动作 Z 超出时由 competition_set_z_limits 自动夹紧 */
            if (!chassis_lift_idle()) {
                return send_err(req, "{\"ok\":0,\"msg\":\"请先停止升降再标定\"}");
            }
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            int32_t pos = stepper_get_position(AXIS_LIFT);
            int32_t old_pick = cfg.manipulator.z_ground_pick;
            int32_t old_tray = cfg.manipulator.z_tray;
            int32_t old_place = cfg.manipulator.z_ground_place;
            esp_err_t cerr;
            if (strcmp(command, "z_set_min") == 0) {
                if (pos >= cfg.manipulator.z_max) {
                    return send_err(req, "{\"ok\":0,\"msg\":\"最低点必须低于最高点\"}");
                }
                cerr = competition_set_z_limits(pos, cfg.manipulator.z_max);
            } else {
                if (pos <= cfg.manipulator.z_min) {
                    return send_err(req, "{\"ok\":0,\"msg\":\"最高点必须高于最低点\"}");
                }
                cerr = competition_set_z_limits(cfg.manipulator.z_min, pos);
            }
            if (cerr != ESP_OK) {
                return send_err(req, "{\"ok\":0,\"msg\":\"设置失败：请先停止自动流程，最高点需高于最低点且行程足够\"}");
            }
            competition_get_config(&cfg);
            bool clamped = (cfg.manipulator.z_ground_pick != old_pick ||
                            cfg.manipulator.z_tray != old_tray ||
                            cfg.manipulator.z_ground_place != old_place);
            char zbuf[192];
            int zn = snprintf(zbuf, sizeof(zbuf),
                              "{\"ok\":1,\"value\":%" PRId32 ",\"zmin\":%" PRId32
                              ",\"zmax\":%" PRId32 ",\"zpick\":%" PRId32
                              ",\"ztray\":%" PRId32 ",\"zplace\":%" PRId32
                              ",\"clamped\":%d}",
                              pos, cfg.manipulator.z_min, cfg.manipulator.z_max,
                              cfg.manipulator.z_ground_pick, cfg.manipulator.z_tray,
                              cfg.manipulator.z_ground_place, clamped ? 1 : 0);
            return send_json(req, zbuf, zn);
        } else if (strcmp(command, "gripper_open") == 0 || strcmp(command, "gripper_close") == 0) {
            /* 直接使用示教保存的张开/夹紧角度 */
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            uint16_t target = (command[8] == 'o') ? cfg.manipulator.gripper_open
                                                  : cfg.manipulator.gripper_closed;
            err = lu9685_move_deg(LU9685_CH_GRIPPER, (float)target);
        } else if (strcmp(command, "gripper_reset") == 0) {
            err = competition_reset_gripper();
            if (err == ESP_OK) {
                return send_ok(req);
            }
            return send_err(req, "{\"ok\":0,\"msg\":\"复位失败：请先停止自动流程\"}");
        } else if (strcmp(command, "gripper_zero") == 0) {
            /* 把夹爪当前角度记为闭爪零位（角度下限），之后所有命令不得低于它 */
            competition_config_t cfg = { 0 };
            competition_get_config(&cfg);
            int v = (int)lroundf(lu9685_get_pos_deg(LU9685_CH_GRIPPER));
            if (v < 0) {
                v = 0;
            } else if (v > 179) {
                v = 179;
            }
            cfg.manipulator.gripper_min_deg = (uint16_t)v;
            competition_status_t st = { 0 };
            competition_get_status(&st);
            err = competition_set_config(&cfg, st.config_confirmed);
            if (err == ESP_OK) {
                settings_save_competition(&cfg, st.config_confirmed);
            }
        } else if (strcmp(command, "tray_zero") == 0) {
            err = tray_controller_set_zero();
        } else if (strcmp(command, "tray_next") == 0) {
            err = tray_controller_start_next();
        } else if (strcmp(command, "tray_to") == 0) {
            int slot = -1;
            if (!query_int(req, "slot", &slot) || slot < 0 || slot >= TRAY_SLOT_COUNT) {
                return send_err(req, "{\"ok\":0,\"msg\":\"slot=0..2 required\"}");
            }
            err = tray_controller_start_to((uint8_t)slot);
        } else {
            return send_err(req, "{\"ok\":0,\"msg\":\"unknown command\"}");
        }
    }
    if (err != ESP_OK) {
        return send_err(req, "{\"ok\":0,\"msg\":\"precondition or device error\"}");
    }
    return send_ok(req);
}

#define READ_CFG_INT(key, field) do { int value; if (query_int(req, key, &value)) { field = value; cfg_changed = true; } } while (0)
#define READ_CFG_FLOAT(key, field) do { float value; if (query_float(req, key, &value)) { field = value; cfg_changed = true; } } while (0)

static esp_err_t competition_config_handler(httpd_req_t *req)
{
    if (!manual_allowed(req)) {
        return ESP_OK;
    }
    competition_config_t cfg = { 0 };
    bool cfg_changed = false;
    competition_get_config(&cfg);
    READ_CFG_INT("zpick", cfg.manipulator.z_ground_pick);
    READ_CFG_INT("ztray", cfg.manipulator.z_tray);
    READ_CFG_INT("zplace", cfg.manipulator.z_ground_place);
    READ_CFG_INT("ztrans", cfg.manipulator.z_transport);
    READ_CFG_INT("zmin", cfg.manipulator.z_min);
    READ_CFG_INT("zmax", cfg.manipulator.z_max);
    READ_CFG_INT("bstow", cfg.manipulator.base_stow);
    READ_CFG_INT("bpick", cfg.manipulator.base_pick);
    READ_CFG_INT("btray", cfg.manipulator.base_tray);
    READ_CFG_INT("bplace", cfg.manipulator.base_place);
    READ_CFG_INT("gopen", cfg.manipulator.gripper_open);
    READ_CFG_INT("gclose", cfg.manipulator.gripper_closed);
    READ_CFG_INT("gzmin", cfg.manipulator.gripper_min_deg);
    READ_CFG_INT("tray0", cfg.manipulator.tray_angles[0]);
    READ_CFG_INT("tray1", cfg.manipulator.tray_angles[1]);
    READ_CFG_INT("tray2", cfg.manipulator.tray_angles[2]);
    READ_CFG_INT("bms", cfg.manipulator.base_settle_ms);
    READ_CFG_INT("gms", cfg.manipulator.gripper_settle_ms);
    READ_CFG_FLOAT("lsps", cfg.manipulator.lift_speed_sps);
    READ_CFG_INT("mcx", cfg.material_target_cx);
    READ_CFG_INT("mcy", cfg.material_target_cy);
    READ_CFG_INT("rcx", cfg.ring_target_cx);
    READ_CFG_INT("rcy", cfg.ring_target_cy);
    READ_CFG_INT("tol", cfg.vision_tolerance_px);
    READ_CFG_INT("minconf", cfg.vision_min_confidence);
    READ_CFG_INT("maxiter", cfg.max_align_iterations);
    READ_CFG_INT("xsign", cfg.vision_x_sign);
    READ_CFG_INT("ysign", cfg.vision_y_sign);
    READ_CFG_FLOAT("nudge", cfg.align_nudge_mm);
    READ_CFG_FLOAT("asps", cfg.align_speed_sps);
    READ_CFG_INT("tspeed", cfg.tray_speed_angle);
    READ_CFG_INT("tms", cfg.tray_index_ms);
    READ_CFG_INT("tsoft", cfg.tray_soft_ms);
    READ_CFG_INT("tvspd", cfg.tray_vision_speed);
    READ_CFG_INT("tvms60", cfg.tray_vision_ms60);
    READ_CFG_INT("tvstepms", cfg.tray_vision_step_ms);
    READ_CFG_INT("senter", cfg.source_enter_mm);
    READ_CFG_INT("sstep", cfg.source_step_mm);
    READ_CFG_INT("sside", cfg.source_side_mm);
    READ_CFG_INT("sfwd", cfg.source_forward_mm);
    READ_CFG_INT("sexit", cfg.source_exit_mm);
    READ_CFG_INT("tenter", cfg.target_enter_mm);
    READ_CFG_INT("tstep", cfg.target_step_mm);
    READ_CFG_INT("tvis", cfg.tray_vision_enable);
    READ_CFG_INT("tcx", cfg.tray_target_cx);
    READ_CFG_INT("tcy", cfg.tray_target_cy);
    READ_CFG_INT("ttol", cfg.tray_tolerance_px);
    READ_CFG_INT("tstepms", cfg.tray_step_ms);
    READ_CFG_INT("tmax", cfg.tray_max_steps);
    READ_CFG_INT("tdir", cfg.tray_dir_sign);
    READ_CFG_INT("sblack", cfg.station.min_black);
    READ_CFG_INT("sconfirm", cfg.station.confirm_frames);
    READ_CFG_INT("sclear", cfg.station.clear_max_black);
    READ_CFG_INT("srearm", cfg.station.rearm_frames);
    READ_CFG_INT("sinterval", cfg.station.min_interval_ms);
    READ_CFG_INT("signore", cfg.station_ignore_mm);
    int confirm = 0;
    bool has_confirm = query_int(req, "confirm", &confirm);
    if (!cfg_changed && !has_confirm) {
        /* 没有任何已知字段（多半是键名拼错）时明确报错，而不是静默重确认旧值。 */
        return send_err(req, "{\"ok\":0,\"msg\":\"no recognized config fields\"}");
    }
    /* 限位优先级最高：运输/动作 Z 超出 [z_min, z_max] 时自动夹紧 */
    manipulator_clamp_z_targets(&cfg.manipulator, cfg.manipulator.z_min,
                                cfg.manipulator.z_max);
    esp_err_t err = competition_set_config(&cfg, confirm != 0);
    if (err == ESP_OK) {
        /* 标定值持久化：下次上电直接恢复，动作脚本无需重填 */
        settings_save_competition(&cfg, confirm != 0);
    }
    return (err == ESP_OK) ? send_ok(req) : send_err(req, "{\"ok\":0,\"msg\":\"invalid calibration values\"}");
}

/* 示教：记录当前底座/夹爪/升降姿态到对应动作步骤，并立即持久化。
   默认 mode=abs：直接记录当前值；
   mode=delta：在当前值基础上加减 ddeg（舵机角度）或 dsteps（升降微步）。 */
static esp_err_t competition_teach_handler(httpd_req_t *req)
{
    if (!manual_allowed_or_debug(req)) {
        return ESP_OK;
    }
    char step[24];
    if (!query_value(req, "step", step, sizeof(step))) {
        return send_err(req, "{\"ok\":0,\"msg\":\"step required\"}");
    }
    char mode[8] = "abs";
    (void)query_value(req, "mode", mode, sizeof(mode));
    bool delta = (strcmp(mode, "delta") == 0);

    competition_config_t cfg = { 0 };
    competition_get_config(&cfg);
    competition_status_t st = { 0 };
    competition_get_status(&st);

    /* 舵机类：bstow/bpick/btray/bplace、tray0~2、gopen/gclose、gzmin */
    uint16_t *angle_field = NULL;
    uint8_t servo_ch = 0xFF;
    if (strcmp(step, "bstow") == 0) {
        angle_field = &cfg.manipulator.base_stow;
    } else if (strcmp(step, "bpick") == 0) {
        angle_field = &cfg.manipulator.base_pick;
    } else if (strcmp(step, "btray") == 0) {
        angle_field = &cfg.manipulator.base_tray;
    } else if (strcmp(step, "bplace") == 0) {
        angle_field = &cfg.manipulator.base_place;
    } else if (strcmp(step, "tray0") == 0) {
        angle_field = &cfg.manipulator.tray_angles[0];
    } else if (strcmp(step, "tray1") == 0) {
        angle_field = &cfg.manipulator.tray_angles[1];
    } else if (strcmp(step, "tray2") == 0) {
        angle_field = &cfg.manipulator.tray_angles[2];
    } else if (strcmp(step, "gopen") == 0) {
        angle_field = &cfg.manipulator.gripper_open;
    } else if (strcmp(step, "gclose") == 0) {
        angle_field = &cfg.manipulator.gripper_closed;
    } else if (strcmp(step, "gzmin") == 0) {
        angle_field = &cfg.manipulator.gripper_min_deg;
    }

    /* 升降类：zpick/ztray/zplace/ztrans（绝对微步） */
    int32_t *z_field = NULL;
    if (strcmp(step, "ztrans") == 0) {
        z_field = &cfg.manipulator.z_transport;
    } else if (strcmp(step, "zpick") == 0) {
        z_field = &cfg.manipulator.z_ground_pick;
    } else if (strcmp(step, "ztray") == 0) {
        z_field = &cfg.manipulator.z_tray;
    } else if (strcmp(step, "zplace") == 0) {
        z_field = &cfg.manipulator.z_ground_place;
    }

    long current = 0;
    long value = 0;
    if (angle_field != NULL) {
        servo_ch = (strcmp(step, "gopen") == 0 || strcmp(step, "gclose") == 0 ||
                    strcmp(step, "gzmin") == 0)
                       ? LU9685_CH_GRIPPER
                       : LU9685_CH_BASE;
        if (!lu9685_available()) {
            return send_err(req, "{\"ok\":0,\"msg\":\"LU9685 offline\"}");
        }
        /* 缓动期间读到的是目标角而不是实际角，必须等运动完成 */
        if (lu9685_pos_move_active(servo_ch)) {
            return send_err(req, "{\"ok\":0,\"msg\":\"舵机正在缓动，请等待到位后再记录\"}");
        }
        current = (long)lroundf(lu9685_get_pos_deg(servo_ch));
        value = current;
        if (delta) {
            float ddeg = 0.0f;
            if (!query_float(req, "ddeg", &ddeg)) {
                return send_err(req, "{\"ok\":0,\"msg\":\"delta 模式需要 ddeg\"}");
            }
            value = (long)lroundf((float)current + ddeg);
        }
        if (value < 0 || value > 180) {
            return send_err(req, "{\"ok\":0,\"msg\":\"角度必须在 0~180°\"}");
        }
        /* 闭爪零位是角度下限，180 会让限位区间为空 */
        if (strcmp(step, "gzmin") == 0 && value > 179) {
            value = 179;
        }
        *angle_field = (uint16_t)value;
    } else if (z_field != NULL) {
        if (!chassis_lift_idle()) {
            return send_err(req, "{\"ok\":0,\"msg\":\"升降正在运动，请等待停止后再记录\"}");
        }
        current = (long)stepper_get_position(AXIS_LIFT);
        value = current;
        if (delta) {
            int dsteps = 0;
            if (!query_int(req, "dsteps", &dsteps)) {
                return send_err(req, "{\"ok\":0,\"msg\":\"delta 模式需要 dsteps\"}");
            }
            value = current + (long)dsteps;
        }
        /* 标定即真源：记录的新工位若在旧限位外，自动扩展限位；
           不再用旧限位拒绝标定（否则每次标定都提示“超出升降限位”）。 */
        *z_field = (int32_t)value;
        if (value < (long)cfg.manipulator.z_min) {
            cfg.manipulator.z_min = (int32_t)value;
        }
        if (value > (long)cfg.manipulator.z_max) {
            cfg.manipulator.z_max = (int32_t)value;
        }
        manipulator_clamp_z_targets(&cfg.manipulator, cfg.manipulator.z_min,
                                    cfg.manipulator.z_max);
    } else {
        return send_err(req, "{\"ok\":0,\"msg\":\"unknown step\"}");
    }

    if (cfg.manipulator.gripper_open == cfg.manipulator.gripper_closed) {
        return send_err(req, "{\"ok\":0,\"msg\":\"张开与夹紧角度不能相同\"}");
    }
    esp_err_t err = competition_set_config(&cfg, st.config_confirmed);
    if (err != ESP_OK) {
        return send_err(req, "{\"ok\":0,\"msg\":\"teach rejected (running/tray busy/invalid)\"}");
    }
    settings_save_competition(&cfg, st.config_confirmed);

    char buf[128];
    int n = snprintf(buf, sizeof(buf),
                     "{\"ok\":1,\"step\":\"%s\",\"value\":%ld,\"current\":%ld}",
                     step, value, current);
    return send_json(req, buf, n);
}

/* ---------------- K230 翻转控制（网页只调左右/上下） ---------------- */
static esp_err_t k230_config_handler(httpd_req_t *req)
{
    k230_link_status_t st;
    k230_link_get_status(&st);
    int hm = (st.flip_flags & 0x01) ? 1 : 0;
    int vm = (st.flip_flags & 0x02) ? 1 : 0;

    int v;
    bool hm_set = false;
    bool vm_set = false;
    if (query_int(req, "hm", &v)) {
        hm = v ? 1 : 0;
        hm_set = true;
    }
    if (query_int(req, "vm", &v)) {
        vm = v ? 1 : 0;
        vm_set = true;
    }

    if (hm_set || vm_set) {
        if (!manual_allowed_or_debug(req)) {
            return ESP_OK;
        }
        k230_link_set_flip(hm != 0, vm != 0);
        settings_save_k230_flip((uint8_t)((hm ? 1 : 0) | (vm ? 2 : 0)));
    }

    char buf[128];
    int n = snprintf(buf, sizeof(buf),
                     "{\"ok\":1,\"hm\":%d,\"vm\":%d,\"online\":%d}",
                     hm, vm, k230_link_online() ? 1 : 0);
    (void)send_json(req, buf, n);
    return ESP_OK;
}

esp_err_t web_server_start(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    /* /api/competition 的 4KB JSON 缓冲区 + snprintf 参数全部在本任务栈上，
       8192 余量偏紧，提高到 12KB。 */
    config.stack_size = 12288;
    config.max_uri_handlers = 28;
    config.max_uri_len = 1024;
    config.lru_purge_enable = true;
    config.keep_alive_enable = true;
    config.server_port = 80;
    httpd_handle_t server = NULL;
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        return err;
    }
    static const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = index_handler },
        { .uri = "/favicon.ico", .method = HTTP_GET, .handler = favicon_handler },
        { .uri = "/api/status", .method = HTTP_GET, .handler = status_handler },
        { .uri = "/api/move", .method = HTTP_GET, .handler = move_handler },
        { .uri = "/api/mode", .method = HTTP_GET, .handler = mode_handler },
        { .uri = "/api/en", .method = HTTP_GET, .handler = enable_handler },
        { .uri = "/api/lift", .method = HTTP_GET, .handler = lift_handler },
        { .uri = "/api/lift_step", .method = HTTP_GET, .handler = lift_step_handler },
        { .uri = "/api/lift_to", .method = HTTP_GET, .handler = lift_to_handler },
        { .uri = "/api/translate", .method = HTTP_GET, .handler = translate_handler },
        { .uri = "/api/servo", .method = HTTP_GET, .handler = servo_handler },
        { .uri = "/api/line", .method = HTTP_GET, .handler = line_handler },
        { .uri = "/api/stop", .method = HTTP_GET, .handler = stop_handler },
        { .uri = "/api/estop", .method = HTTP_GET, .handler = estop_handler },
        { .uri = "/api/estop/clear", .method = HTTP_GET, .handler = estop_clear_handler },
        { .uri = "/thresh", .method = HTTP_GET, .handler = thresh_handler },
        { .uri = "/speed", .method = HTTP_GET, .handler = speed_handler },
        { .uri = "/api/speed", .method = HTTP_GET, .handler = speed_handler },
        { .uri = "/servo_pulse", .method = HTTP_GET, .handler = servo_pulse_handler },
        { .uri = "/servo_center", .method = HTTP_GET, .handler = servo_center_handler },
        { .uri = "/servo_stop", .method = HTTP_GET, .handler = servo_stop_handler },
        { .uri = "/api/competition", .method = HTTP_GET, .handler = competition_status_handler },
        { .uri = "/api/competition/cmd", .method = HTTP_GET, .handler = competition_command_handler },
        { .uri = "/api/competition/config", .method = HTTP_GET, .handler = competition_config_handler },
        { .uri = "/api/competition/teach", .method = HTTP_GET, .handler = competition_teach_handler },
        { .uri = "/api/k230", .method = HTTP_GET, .handler = k230_config_handler },
        { .uri = "/settings", .method = HTTP_GET, .handler = settings_handler },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); ++i) {
        err = httpd_register_uri_handler(server, &uris[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "register %s failed: %s", uris[i].uri, esp_err_to_name(err));
            return err;
        }
    }
    ESP_LOGI(TAG, "HTTP console ready: http://%s/", wifi_sta_ip());
    return ESP_OK;
}
