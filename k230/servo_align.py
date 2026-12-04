# 正点原子 DNK230D（K230D BOX）视觉节点
#
# 功能：
#   1. 640x480 板载屏实时显示摄像头画面、ROI、轮子禁区、准星、物料框与偏移量
#   2. 通过 PORT1（UART1，GPIO40/41，115200 8N1）与 ESP32-S3 通信
#   3. 锁定本地标定的 LAB 阈值、ROI 与过滤参数，彻底屏蔽 ESP32 下发的配置覆盖
#   4. 双轨过滤（内部严格 + 边缘残缺宽容）+ 右下麦轮空间禁区与暗色亮度拦截
#
# 接线（PORT1 = UART1，官方例程/原理图确认）：
#   K230 PORT1 GPIO40(TX) → ESP GPIO44(RX)
#   K230 PORT1 GPIO41(RX) ← ESP GPIO43(TX)
#   两板必须共地。
import time
import math
import struct
import os

from machine import UART
from machine import FPIOA

from media.sensor import Sensor
from media.display import Display
from media.media import MediaManager


#THRESHOLDS = [
#    (32, 36, 5, 127, -128, 127),
#    #(50, 73, -55, 14, 18, 127),     # 0: 黄色物料（按 COLOR_RED 槽位上报）
#    (62, 73, -32, -15, -128, 127),# 1: 绿
#        # 2: 蓝（B 通道严格为负，绝不吞并地面与黄色物料）
#    (16, 28, 8, 47, -54, 127),
#]

THRESHOLDS = [
    (48, 85, -128, 127, -128, 127),
]

# 物料 / 靶环 ROI 与面积阈值（VGA 640x480 坐标）
MATERIAL_ROI = (20, 0, 600, 310)
RING_ROI = (40, 30, 560, 400)
# 底层初筛门槛 350，保证边缘只露出 1/4 的物料也能进入 filter_blobs
MATERIAL_MIN_PIXELS = 350
MATERIAL_MIN_AREA = 350
RING_MIN_PIXELS = 350
RING_MIN_AREA = 350

# 麦克纳姆轮空间禁区 (x0, y0, x1, y1)：根据实拍画面精确框住右下角伸入视野的轮子
WHEEL_EXCLUDE_ZONES = [
    (0, 295, 190, 480),     # 左下轮兜底禁区
    (440, 195, 640, 480),   # 右下轮精准禁区（盖住 y=215 附近的轮子顶部）
]
# 最低平均亮度过滤：剔除黑色麦轮轮毂/深色辊子的暗部反光（0~100）
MIN_BLOB_LUMA = 38

# 物料盘：黑胶带/圆检测（保留兼容）
TRAY_THRESHOLDS = [(30, 100, -51, 127, -28, 100)]
TRAY_ROI = (120, 40, 400, 240)
TRAY_CIRCLE_ROI = TRAY_ROI
TRAY_R_MIN = 40
TRAY_R_MAX = 170
TRAY_CIRCLE_THRESHOLD = 2500
TRAY_MIN_PIXELS = 2000
TRAY_MIN_AREA = 2000
TRAY_USE_CIRCLES = True

# 画面与准星
FRAME_W = 640
FRAME_H = 480
RETICLE_X = 320
RETICLE_Y = 240
RETICLE_REGION = 20      # 半宽/半高 px；物料中心落在方框内即 ALIGNED
TRAY_TARGET_X = 320
TRAY_TARGET_Y = 160

DETECTION_MS = 80        # 12.5 Hz
HEARTBEAT_MS = 500
STABLE_FRAMES = 3
STRICT_ROI = True        # 严格只看 ROI，绝不回退全图扫描

MODE_IDLE, MODE_MATERIAL, MODE_RING, MODE_TRAY = 0, 1, 2, 3
COLOR_UNKNOWN, COLOR_RED, COLOR_GREEN, COLOR_BLUE = 0, 1, 2, 3
TYPE_COMMAND, TYPE_HEARTBEAT, TYPE_ACK, TYPE_DETECTION, TYPE_TARGET, TYPE_CONFIG, TYPE_FLIP, TYPE_FLIP_STATE = (
    0x01, 0x02, 0x03, 0x10, 0x04, 0x05, 0x06, 0x07)

# 靶环：灰度图 + 霍夫圆检测（MODE_RING）
# 现场优先调 RING_CIRCLE_THRESHOLD / R_MIN / R_MAX / ROI；
# 灰度检测没有颜色信息，默认上报 COLOR_UNKNOWN，ESP 靶环流程需接受 UNKNOWN。
RING_USE_CIRCLES = True
RING_CIRCLE_ROI = RING_ROI
RING_R_MIN = 20
RING_R_MAX = 200
RING_CIRCLE_THRESHOLD = 2500
RING_R_STEP = 2
RING_X_STRIDE = 2
RING_Y_STRIDE = 2
RING_PICK_BY_DISTANCE = False   # False=取半径最大的圆（通常离车最近）
RING_CIRCLE_CONFIDENCE = 80
RING_REPORT_COLOR = COLOR_UNKNOWN
RING_STABLE_CENTER_PX = 25      # 连续圆之间允许的圆心抖动
RING_STABLE_RADIUS_PX = 15      # 连续圆之间允许的半径抖动

MATERIAL_COLORS = [COLOR_RED, COLOR_GREEN, COLOR_BLUE]
USE_COLOR_FILTER = True
USE_SHAPE_FILTER = True

# 形状过滤参数：ROI 内部完整目标（严格） vs ROI 边缘截断目标（宽容）
MATERIAL_FULL_MIN_AREA = 1000
MATERIAL_MAX_AREA = 130000
MATERIAL_MIN_FILL = 0.35
MATERIAL_MAX_ASPECT = 1.75
MATERIAL_MIN_ROUND = 0.30

RING_FULL_MIN_AREA = 1000
RING_MAX_AREA = 130000
RING_MIN_FILL = 0.30
RING_MAX_ASPECT = 1.75
RING_MIN_ROUND = 0.30

# 边缘截断容差参数（色块贴近 ROI 边界 <= 6px 时自动启用）
EDGE_MARGIN_PX = 6
EDGE_MIN_AREA = 350
EDGE_MIN_FILL = 0.32
EDGE_MAX_ASPECT = 3.20

PICK_BY_DISTANCE = False

# ========================= 串口端口选择 =========================
UART_ID = UART.UART1
UART_TX_PIN = 40
UART_RX_PIN = 41
UART_TX_FUNC = FPIOA.UART1_TXD
UART_RX_FUNC = FPIOA.UART1_RXD
LINK_DEBUG = False

PROFILES = {
    MODE_MATERIAL: {"roi": MATERIAL_ROI, "min_pixels": MATERIAL_MIN_PIXELS,
                    "min_area": MATERIAL_MIN_AREA,
                    "full_min_area": MATERIAL_FULL_MIN_AREA,
                    "max_area": MATERIAL_MAX_AREA,
                    "min_fill": MATERIAL_MIN_FILL,
                    "max_aspect": MATERIAL_MAX_ASPECT,
                    "min_round": MATERIAL_MIN_ROUND,
                    "allow_edge": True,
                    "colors": MATERIAL_COLORS},
    MODE_RING:     {"roi": RING_ROI, "min_pixels": RING_MIN_PIXELS,
                    "min_area": RING_MIN_AREA,
                    "full_min_area": RING_FULL_MIN_AREA,
                    "max_area": RING_MAX_AREA,
                    "min_fill": RING_MIN_FILL,
                    "max_aspect": RING_MAX_ASPECT,
                    "min_round": RING_MIN_ROUND,
                    "allow_edge": True,
                    "colors": MATERIAL_COLORS},
    MODE_TRAY:     {"roi": TRAY_ROI, "min_pixels": TRAY_MIN_PIXELS,
                    "min_area": TRAY_MIN_AREA,
                    "full_min_area": TRAY_MIN_AREA,
                    "thresholds": TRAY_THRESHOLDS,
                    "max_area": 120000, "min_fill": 0.20, "max_aspect": 8.0,
                    "allow_edge": False},
}

COLOR_STYLES = {
    COLOR_RED:   ("YELLOW/RED", (255, 220, 50)),
    COLOR_GREEN: ("GREEN", (50, 255, 50)),
    COLOR_BLUE:  ("BLUE", (50, 150, 255)),
}


# ========================= 协议层 =========================
def crc8(data):
    crc = 0x00
    for byte in data:
        crc ^= byte
        for _ in range(8):
            if crc & 0x80:
                crc = ((crc << 1) ^ 0x07) & 0xFF
            else:
                crc = (crc << 1) & 0xFF
    return crc


def build_frame(msg_type, seq, payload):
    body = bytes((0x01, msg_type, seq & 0xFF, len(payload))) + payload
    return b"\xA5\x5A" + body + bytes((crc8(body),))


_rx = b""


def parse_frames(data):
    global _rx
    frames = []
    if data:
        _rx += data
    while True:
        index = _rx.find(b"\xA5\x5A")
        if index < 0:
            _rx = b"\xA5" if _rx[-1:] == b"\xA5" else b""
            break
        if index:
            _rx = _rx[index:]
        if len(_rx) < 6:
            break
        length = _rx[5]
        if _rx[2] != 0x01 or length > 64:
            _rx = _rx[1:]
            continue
        total = length + 7
        if len(_rx) < total:
            break
        if crc8(_rx[2:total - 1]) != _rx[total - 1]:
            _rx = _rx[1:]
            continue
        frames.append((_rx[3], _rx[4], bytes(_rx[6:total - 1])))
        _rx = _rx[total:]
    return frames


def code_to_color(code):
    if code & 0x01:
        return COLOR_RED
    if code & 0x02:
        return COLOR_GREEN
    if code & 0x04:
        return COLOR_BLUE
    return COLOR_UNKNOWN


def code_to_colors(code):
    colors = []
    if code & 0x01:
        colors.append(COLOR_RED)
    if code & 0x02:
        colors.append(COLOR_GREEN)
    if code & 0x04:
        colors.append(COLOR_BLUE)
    return colors


def in_wheel_zone(cx, cy):
    """判断质心是否落在左右麦克纳姆轮物理禁区内。"""
    for x0, y0, x1, y1 in WHEEL_EXCLUDE_ZONES:
        if x0 <= cx <= x1 and y0 <= cy <= y1:
            return True
    return False


def is_blob_edge_clipped(b, roi):
    """判断色块外接矩形是否紧贴 ROI 边界（代表刚进入视野、被切掉一半或1/4）。"""
    rx, ry, rw, rh = roi
    bx, by, bw, bh = b.x(), b.y(), b.w(), b.h()
    near_left = (bx - rx) <= EDGE_MARGIN_PX
    near_right = ((rx + rw) - (bx + bw)) <= EDGE_MARGIN_PX
    near_top = (by - ry) <= EDGE_MARGIN_PX
    near_bottom = ((ry + rh) - (by + bh)) <= EDGE_MARGIN_PX
    return near_left or near_right or near_top or near_bottom


def detect_blobs(img, profile):
    """只在 profile["roi"] 内找色块；ROI 无目标就返回空，绝不回退全图。"""
    thresholds = profile.get("thresholds", THRESHOLDS)
    try:
        return img.find_blobs(
            thresholds,
            roi=profile["roi"],
            pixels_threshold=profile["min_pixels"],
            area_threshold=profile["min_area"],
            merge=False,
        )
    except Exception:
        return []


def filter_blobs(img, blobs, profile, check_wheel=True):
    """双轨过滤 + 麦轮空间禁区 + 暗色轮毂亮度拦截。"""
    if not blobs:
        return [], set()
    roi = profile["roi"]
    full_min_area = profile.get("full_min_area", 1000)
    max_area = profile.get("max_area", 130000)
    min_fill = profile.get("min_fill", 0.35)
    max_aspect = profile.get("max_aspect", 1.75)
    min_round = profile.get("min_round", 0.0)
    allow_edge = profile.get("allow_edge", False)
    colors = profile.get("colors")

    out = []
    edge_ids = set()
    for b in blobs:
        w = b.w()
        h = b.h()
        if w <= 0 or h <= 0:
            continue

        # 1. 排除麦克纳姆轮物理禁区
        if check_wheel and in_wheel_zone(b.cx(), b.cy()):
            continue

        # 2. 排除黑色麦轮轮毂/深色辊子的暗部反光
        if check_wheel and MIN_BLOB_LUMA > 0:
            try:
                if img.get_statistics(roi=b.rect()).l_mean() < MIN_BLOB_LUMA:
                    continue
            except Exception:
                pass

        # 3. 颜色通道过滤
        if USE_COLOR_FILTER and colors is not None:
            matched = code_to_colors(b.code())
            if not any(c in colors for c in matched):
                continue

        # 4. 形状过滤（边缘残缺宽容 vs 内部完整严格）
        if USE_SHAPE_FILTER:
            area = b.area()
            if area <= 0 or area > max_area:
                continue
            fill = area / float(w * h)
            aspect = max(w / float(h), h / float(w))
            clipped = allow_edge and is_blob_edge_clipped(b, roi)

            if clipped:
                if area < EDGE_MIN_AREA:
                    continue
                if fill < EDGE_MIN_FILL:
                    continue
                if aspect > EDGE_MAX_ASPECT:
                    continue
                edge_ids.add(id(b))
            else:
                if area < full_min_area:
                    continue
                if fill < min_fill:
                    continue
                if aspect > max_aspect:
                    continue
                if min_round > 0.0 and b.roundness() < min_round:
                    continue
        out.append(b)
    return out, edge_ids


def find_ring_circles(img):
    """MODE_RING：转灰度后做霍夫圆检测，返回候选圆列表（已排除麦轮禁区）。

    优先使用灰度副本，避免破坏用于显示的 RGB 图；若该固件不支持
    to_grayscale(copy=True)，退回直接在原图调用 find_circles（内部同样按灰度处理）。
    """
    gray = img
    try:
        gray = img.to_grayscale(copy=True)
    except Exception:
        gray = img
    try:
        circles = gray.find_circles(
            roi=RING_CIRCLE_ROI,
            x_stride=RING_X_STRIDE,
            y_stride=RING_Y_STRIDE,
            threshold=RING_CIRCLE_THRESHOLD,
            r_min=RING_R_MIN,
            r_max=RING_R_MAX,
            r_step=RING_R_STEP,
        )
    except Exception:
        circles = []
    if not circles:
        return []
    return [c for c in circles if not in_wheel_zone(c.x(), c.y())]


# ========================= 硬件初始化 =========================
fpioa = FPIOA()
fpioa.set_function(UART_TX_PIN, UART_TX_FUNC)
fpioa.set_function(UART_RX_PIN, UART_RX_FUNC)

uart = UART(UART_ID, baudrate=115200,
            bits=UART.EIGHTBITS, parity=UART.PARITY_NONE,
            stop=UART.STOPBITS_ONE)

sensor = Sensor(width=1280, height=960)
sensor.reset()
sensor.set_framesize(Sensor.VGA)        # 640x480
sensor.set_pixformat(Sensor.RGB565)

Display.init(Display.ST7701, width=FRAME_W, height=FRAME_H,
             fps=90, to_ide=True)
MediaManager.init()
sensor.run()

time.sleep(2)


def uart_send(raw):
    global tx_frames
    try:
        uart.write(raw)
        tx_frames += 1
    except Exception:
        pass


def apply_flip(flags):
    """网页只控左右/上下翻转；阈值/ROI 始终使用本文件顶部参数。"""
    global FLIP_HMIRROR, FLIP_VMIRROR, SW_HFLIP, SW_VFLIP
    h = bool(flags & 0x01)
    v = bool(flags & 0x02)
    if h == FLIP_HMIRROR and v == FLIP_VMIRROR:
        return
    FLIP_HMIRROR = h
    FLIP_VMIRROR = v
    SW_HFLIP = False
    SW_VFLIP = False
    try:
        sensor.set_hmirror(h)
    except Exception:
        SW_HFLIP = h
    try:
        sensor.set_vmirror(v)
    except Exception:
        SW_VFLIP = v


def flip_state():
    return (1 if FLIP_HMIRROR else 0) | (2 if FLIP_VMIRROR else 0)


# ========================= 主循环 =========================
mode = MODE_IDLE
det_seq = 0
ack_seq = 0
hb_seq = 0
last_det = 0
last_hb = time.ticks_ms()
last_esp_ms = 0
tx_frames = 0
rx_frames = 0
last_stat_ms = 0
stable_color = COLOR_UNKNOWN
stable_count = 0
stable_ring_cx = 0
stable_ring_cy = 0
stable_ring_r = 0
reticle_x = RETICLE_X
reticle_y = RETICLE_Y
reticle_region = RETICLE_REGION
flip_seq = 0
FLIP_HMIRROR = False
FLIP_VMIRROR = False
SW_HFLIP = False
SW_VFLIP = False

os.exitpoint(os.EXITPOINT_ENABLE)

try:
    while True:
        os.exitpoint()
        now = time.ticks_ms()

        # 1. 接收 ESP 命令并 ACK（已彻底忽略 TYPE_CONFIG 0x05，防止覆盖本地阈值/ROI/镜像）
        try:
            incoming = uart.read(128)
        except Exception:
            incoming = None
        if incoming:
            frames = parse_frames(incoming)
            if frames:
                last_esp_ms = now
                rx_frames += len(frames)
            for msg_type, seq, payload in frames:
                if msg_type == TYPE_COMMAND and len(payload) == 1 \
                        and payload[0] <= MODE_TRAY:
                    if payload[0] != mode:
                        stable_color = COLOR_UNKNOWN
                        stable_count = 0
                        stable_ring_cx = 0
                        stable_ring_cy = 0
                        stable_ring_r = 0
                    mode = payload[0]
                    uart_send(build_frame(TYPE_ACK, ack_seq,
                                          bytes((seq, mode))))
                    ack_seq = (ack_seq + 1) & 0xFF
                elif msg_type == TYPE_TARGET and len(payload) >= 6:
                    reticle_x = max(0, min(FRAME_W - 1,
                                           payload[0] | (payload[1] << 8)))
                    reticle_y = max(0, min(FRAME_H - 1,
                                           payload[2] | (payload[3] << 8)))
                    reticle_region = max(2, min(200,
                                                payload[4] | (payload[5] << 8)))
                elif msg_type == TYPE_CONFIG:
                    pass
                elif msg_type == TYPE_FLIP and len(payload) >= 1:
                    apply_flip(payload[0])
                    uart_send(build_frame(TYPE_FLIP_STATE, flip_seq,
                                          bytes((flip_state(),))))
                    flip_seq = (flip_seq + 1) & 0xFF

        # 2. 心跳
        if time.ticks_diff(now, last_hb) >= HEARTBEAT_MS:
            uart_send(build_frame(TYPE_HEARTBEAT, hb_seq, b""))
            hb_seq = (hb_seq + 1) & 0xFF
            last_hb = now

        # 3. 取图
        img = sensor.snapshot()
        if img is None:
            time.sleep_ms(5)
            continue
        if SW_HFLIP or SW_VFLIP:
            try:
                img.replace(hmirror=SW_HFLIP, vflip=SW_VFLIP)
            except Exception:
                pass

        # 准星 + 对准方框
        if mode == MODE_TRAY:
            img.draw_circle(TRAY_TARGET_X, TRAY_TARGET_Y, RETICLE_REGION,
                            color=(255, 200, 0), thickness=2)
            img.draw_cross(TRAY_TARGET_X, TRAY_TARGET_Y,
                           color=(255, 200, 0), size=10, thickness=2)
        else:
            x0 = max(0, reticle_x - reticle_region)
            y0 = max(0, reticle_y - reticle_region)
            x1 = min(FRAME_W - 1, reticle_x + reticle_region)
            y1 = min(FRAME_H - 1, reticle_y + reticle_region)
            img.draw_rectangle(x0, y0, x1 - x0, y1 - y0,
                               color=(255, 255, 255), thickness=1)
            img.draw_cross(reticle_x, reticle_y, color=(255, 255, 255),
                           size=10, thickness=1)
            img.draw_string_advanced(FRAME_W - 200, 8, 18,
                                     "X:%d Y:%d R:%d"
                                     % (reticle_x, reticle_y, reticle_region),
                                     color=(255, 255, 255))
            img.draw_string_advanced(FRAME_W - 200, 32, 14,
                                     "LOCAL CFG LOCKED",
                                     color=(100, 255, 160))

        # 4. 分模式检测
        profile = PROFILES.get(mode)
        preview = False
        if profile is None and mode == MODE_IDLE:
            profile = PROFILES[MODE_MATERIAL]
            preview = True

        blobs = []
        edge_ids = set()
        raw_blobs = 0
        ring_circles = []
        ring_circle = None
        if profile is not None:
            try:
                img.draw_rectangle(profile["roi"], color=(70, 70, 70))
            except Exception:
                pass
            if mode != MODE_TRAY:
                for wx0, wy0, wx1, wy1 in WHEEL_EXCLUDE_ZONES:
                    try:
                        img.draw_rectangle(wx0, wy0, wx1 - wx0, wy1 - wy0,
                                           color=(150, 40, 40))
                    except Exception:
                        pass
            if mode == MODE_RING and RING_USE_CIRCLES:
                # 靶环只用灰度 + 霍夫圆，不再走颜色色块
                ring_circles = find_ring_circles(img)
            else:
                blobs = detect_blobs(img, profile)
                raw_blobs = len(blobs)
                blobs, edge_ids = filter_blobs(img, blobs, profile,
                                               check_wheel=(mode != MODE_TRAY))

        tray_circle = None
        blob = None
        if mode == MODE_TRAY:
            if blobs:
                blob = min(blobs,
                           key=lambda b: (b.cx() - TRAY_TARGET_X) ** 2 +
                                         (b.cy() - TRAY_TARGET_Y) ** 2)
            elif TRAY_USE_CIRCLES:
                blob = None
                try:
                    circles = img.find_circles(
                        roi=TRAY_CIRCLE_ROI,
                        x_stride=2, y_stride=2,
                        threshold=TRAY_CIRCLE_THRESHOLD,
                        r_min=TRAY_R_MIN, r_max=TRAY_R_MAX, r_step=2,
                    )
                    if circles:
                        tray_circle = min(
                            circles,
                            key=lambda c: (c.x() - TRAY_TARGET_X) ** 2 +
                                          (c.y() - TRAY_TARGET_Y) ** 2)
                except Exception:
                    tray_circle = None
        elif mode == MODE_RING and RING_USE_CIRCLES:
            if ring_circles:
                if RING_PICK_BY_DISTANCE:
                    ring_circle = min(
                        ring_circles,
                        key=lambda c: (c.x() - reticle_x) ** 2 +
                                      (c.y() - reticle_y) ** 2)
                else:
                    ring_circle = max(ring_circles, key=lambda c: c.r())
        else:
            if not blobs:
                blob = None
            elif PICK_BY_DISTANCE:
                blob = min(blobs,
                           key=lambda b: (b.cx() - reticle_x) ** 2 +
                                         (b.cy() - reticle_y) ** 2)
            else:
                blob = max(blobs, key=lambda b: b.pixels())

        detected = (blob is not None) or (tray_circle is not None) or \
                   (ring_circle is not None)
        is_edge_target = (blob is not None) and (id(blob) in edge_ids)
        r = 0
        if tray_circle is not None or ring_circle is not None:
            circle = tray_circle if tray_circle is not None else ring_circle
            cx = circle.x()
            cy = circle.y()
            r = circle.r()
            area = min(int(math.pi * r * r), 65535)
            w = r * 2
            h = r * 2
            confidence = (RING_CIRCLE_CONFIDENCE if ring_circle is not None
                          else 80)
            color = (RING_REPORT_COLOR if ring_circle is not None
                     else COLOR_UNKNOWN)
        elif blob is not None:
            color = code_to_color(blob.code()) if mode != MODE_TRAY else COLOR_UNKNOWN
            cx = blob.cx()
            cy = blob.cy()
            area = min(blob.area(), 65535)
            w = blob.w()
            h = blob.h()
        else:
            color = COLOR_UNKNOWN
            cx = 0
            cy = 0
            area = 0
            w = 0
            h = 0

        if detected:
            if mode == MODE_TRAY:
                target_x, target_y = TRAY_TARGET_X, TRAY_TARGET_Y
                region_px = RETICLE_REGION
            else:
                target_x, target_y = reticle_x, reticle_y
                region_px = reticle_region
            dx = cx - target_x
            dy = cy - target_y
            aligned = abs(dx) <= region_px and abs(dy) <= region_px
            if mode == MODE_RING and ring_circle is not None:
                # 灰度圆没有颜色：用圆心/半径的连续性判断稳定
                if (stable_count > 0 and
                        abs(cx - stable_ring_cx) <= RING_STABLE_CENTER_PX and
                        abs(cy - stable_ring_cy) <= RING_STABLE_CENTER_PX and
                        abs(r - stable_ring_r) <= RING_STABLE_RADIUS_PX):
                    stable_count += 1
                else:
                    stable_count = 1
                stable_ring_cx = cx
                stable_ring_cy = cy
                stable_ring_r = r
            elif color == stable_color:
                stable_count += 1
            else:
                stable_color = color
                stable_count = 1
        else:
            dx = 0
            dy = 0
            aligned = False
            stable_color = COLOR_UNKNOWN
            stable_count = 0
            stable_ring_cx = 0
            stable_ring_cy = 0
            stable_ring_r = 0

        stable = stable_count >= STABLE_FRAMES
        confidence = 0
        if tray_circle is not None or ring_circle is not None:
            confidence = (RING_CIRCLE_CONFIDENCE if ring_circle is not None
                          else 80)
        elif blob is not None and w > 0 and h > 0:
            confidence = max(1, min(100, blob.pixels() * 100 // (w * h)))

        report = detected

        esp_age = time.ticks_diff(now, last_esp_ms) if last_esp_ms else 99999
        link_ok = esp_age <= 2000
        if LINK_DEBUG and time.ticks_diff(now, last_stat_ms) >= 2000:
            print("k230 link: tx=%d rx=%d esp_age=%dms mode=%d"
                  % (tx_frames, rx_frames, esp_age, mode))
            last_stat_ms = now

        # 5. 屏幕显示
        if detected:
            if mode == MODE_TRAY:
                name = "DISH" if tray_circle is not None else "TAPE"
                ui_color = (210, 210, 210)
            elif ring_circle is not None:
                name = "RING"
                ui_color = (0, 255, 255)
            else:
                name, ui_color = COLOR_STYLES.get(color, ("UNKNOWN", (255, 255, 255)))
            if tray_circle is not None or ring_circle is not None:
                img.draw_circle(cx, cy, r, color=ui_color, thickness=2)
            else:
                img.draw_rectangle(blob.rect(), color=ui_color, thickness=2)
            img.draw_cross(cx, cy, color=ui_color, size=8, thickness=2)
            img.draw_line(target_x, target_y, cx, cy,
                          color=(255, 255, 0), thickness=1)
            img.draw_string_advanced(10, 8, 24,
                                     "MODE %d%s  %s" % (mode, " PREVIEW" if preview else "", name),
                                     color=ui_color)
            img.draw_string_advanced(10, 38, 24,
                                     "dx:%d px  dy:%d px" % (dx, dy),
                                     color=(255, 255, 0))
            dir_x = "RIGHT" if dx > 0 else "LEFT"
            dir_y = "DOWN" if dy > 0 else "UP"
            img.draw_string_advanced(10, 68, 20,
                                     "%s %dpx  %s %dpx" % (dir_x, abs(dx), dir_y, abs(dy)),
                                     color=(255, 255, 0))
            status_txt = "ALIGNED" if aligned else ("ALIGNING [EDGE]" if is_edge_target else "ALIGNING...")
            img.draw_string_advanced(10, 98, 20,
                                     status_txt,
                                     color=(0, 255, 0) if aligned else (255, 165, 0))
        else:
            img.draw_string_advanced(10, 8, 24,
                                     "MODE %d  NO TARGET (%d blobs/%d circles)"
                                     % (mode, len(blobs), len(ring_circles)),
                                     color=(200, 200, 200))
            img.draw_string_advanced(10, 38, 18,
                                     "check THRESHOLDS / ROI / Hough params"
                                     if (mode == MODE_RING and RING_USE_CIRCLES)
                                     else "check THRESHOLDS / ROI / min_area",
                                     color=(150, 150, 150))
        img.draw_string_advanced(10, FRAME_H - 100, 16,
                                 "FLIP H:%d V:%d"
                                 % (flip_state() & 1, (flip_state() >> 1) & 1),
                                 color=(180, 220, 255))
        img.draw_string_advanced(10, FRAME_H - 76, 16,
                                 "blobs raw:%d pass:%d  circles:%d"
                                 % (raw_blobs, len(blobs), len(ring_circles)),
                                 color=(160, 160, 160))
        img.draw_string_advanced(10, FRAME_H - 52, 18,
                                 "PORT1 UART1 115200  ESP %s"
                                 % ("OK" if link_ok else "WAIT"),
                                 color=(0, 255, 0) if link_ok else (255, 165, 0))
        img.draw_string_advanced(10, FRAME_H - 28, 18,
                                 "tx:%d rx:%d  area:%d" % (tx_frames, rx_frames, area),
                                 color=(140, 140, 140))

        # 6. 周期上报
        if time.ticks_diff(now, last_det) >= DETECTION_MS:
            flags = ((1 if report else 0) |
                     (2 if (stable and report) else 0) |
                     (4 if (aligned and report) else 0))
            payload = struct.pack("<BBBHHHBB", mode,
                                  color if report else COLOR_UNKNOWN, flags,
                                  cx if report else 0, cy if report else 0,
                                  area if report else 0,
                                  confidence if report else 0, 0)
            uart_send(build_frame(TYPE_DETECTION, det_seq, payload))
            det_seq = (det_seq + 1) & 0xFF
            last_det = now

        Display.show_image(img)
        time.sleep_ms(2)

except KeyboardInterrupt as error:
    print("user stop:", error)
except BaseException as error:
    print("exception:", error)

finally:
    try:
        if isinstance(sensor, Sensor):
            sensor.stop()
    except Exception:
        pass
    try:
        Display.deinit()
    except Exception:
        pass
    try:
        os.exitpoint(os.EXITPOINT_ENABLE_SLEEP)
        time.sleep_ms(100)
    except Exception:
        pass
    try:
        MediaManager.deinit()
    except Exception:
        pass
