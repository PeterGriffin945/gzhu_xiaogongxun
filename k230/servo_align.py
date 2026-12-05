# 正点原子 DNK230D（K230D BOX）视觉节点 — 极简回归 + 靶环内圈锁定版
#
# 功能：
#   1. 640x480 板载屏实时显示摄像头画面、ROI、准星、物料/靶环框与偏移量
#   2. 通过 PORT1（UART1，GPIO40/41，115200 8N1）与 ESP32-S3 通信
#   3. 锁定本地标定的 LAB 阈值与 ROI，彻底屏蔽 ESP32 下发的配置覆盖
#   4. 物料模式用 merge=True + 最大面积；靶环模式用 merge=False + 面积区间锁定最内圈圆心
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

# 触摸屏：不同固件/板型的 TOUCH 支持不完全一致，缺失时只关闭“一键发车”，
# 不影响视觉和串口主流程。
try:
    from machine import TOUCH
except Exception:
    TOUCH = None

from media.sensor import Sensor
from media.display import Display
from media.media import MediaManager

# ========================= 现场参数（只改这里即可） =========================
# LAB 阈值：严格遵循 (L_min, L_max, A_min, A_max, B_min, B_max) 且 min < max
# L_max 适当放宽至 100，防止靶环表面灯光反光造成断环
THRESHOLDS = [
    (19, 47, 12, 57, -14, 127),     # 0: 红/黄物料（对应 COLOR_RED 槽位上报）
    (12, 100, -41, -8, -2, 34),     # 1: 绿
    (15, 100, -20, 35, -75, -18),   # 2: 蓝
]

# 物料参数（保持原样，最稳）
MATERIAL_ROI = (20, 0, 600, 310)
MATERIAL_MIN_PIXELS = 800
MATERIAL_MIN_AREA = 800

# 靶环参数（方案一：放宽 ROI + 面积区间过滤，跳过外圈大弧，死锁正中央最内圈）
RING_ROI = (20, 0, 600, 460)
RING_MIN_PIXELS = 600
RING_MIN_AREA = 600
RING_MAX_AREA = 6500     # 若内圈没框住，看底部 area 数值适当调大（如 8500）；若框到了中圈就调小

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
RETICLE_REGION = 20      # 半宽/半高 px；中心落在方框内即 ALIGNED
TRAY_TARGET_X = 320
TRAY_TARGET_Y = 160

DETECTION_MS = 80        # 12.5 Hz
HEARTBEAT_MS = 500
STABLE_FRAMES = 3

MODE_IDLE, MODE_MATERIAL, MODE_RING, MODE_TRAY = 0, 1, 2, 3
COLOR_UNKNOWN, COLOR_RED, COLOR_GREEN, COLOR_BLUE = 0, 1, 2, 3
TYPE_COMMAND, TYPE_HEARTBEAT, TYPE_ACK, TYPE_DETECTION, TYPE_TARGET, TYPE_CONFIG, TYPE_FLIP, TYPE_FLIP_STATE, TYPE_FLASH, TYPE_START = (
    0x01, 0x02, 0x03, 0x10, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09)

MATERIAL_COLORS = [COLOR_RED, COLOR_GREEN, COLOR_BLUE]

# 抓取确认后 ESP 下发 FLASH：整屏亮物料颜色
FLASH_COLORS = {
    COLOR_RED:   (210, 30, 30),
    COLOR_GREEN: (30, 190, 70),
    COLOR_BLUE:  (30, 80, 220),
}
FLASH_NAMES = {
    COLOR_RED: "RED",
    COLOR_GREEN: "GREEN",
    COLOR_BLUE: "BLUE",
}

# 屏幕右下角“一键发车”按钮（坐标为 640x480 显示坐标）
START_BUTTON = (FRAME_W - 250, FRAME_H - 92, 240, 76)
START_COOLDOWN_MS = 2000

# ========================= 串口端口选择 =========================
UART_ID = UART.UART1
UART_TX_PIN = 40
UART_RX_PIN = 41
UART_TX_FUNC = FPIOA.UART1_TXD
UART_RX_FUNC = FPIOA.UART1_RXD
LINK_DEBUG = False

PROFILES = {
    MODE_MATERIAL: {"roi": MATERIAL_ROI, "min_pixels": MATERIAL_MIN_PIXELS,
                    "min_area": MATERIAL_MIN_AREA, "max_area": 150000,
                    "merge": True, "colors": MATERIAL_COLORS},
    MODE_RING:     {"roi": RING_ROI, "min_pixels": RING_MIN_PIXELS,
                    "min_area": RING_MIN_AREA, "max_area": RING_MAX_AREA,
                    "merge": False, "colors": MATERIAL_COLORS},
    MODE_TRAY:     {"roi": TRAY_ROI, "min_pixels": TRAY_MIN_PIXELS,
                    "min_area": TRAY_MIN_AREA, "max_area": 150000,
                    "merge": True, "thresholds": TRAY_THRESHOLDS},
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


def detect_blobs(img, profile):
    """按模式执行纯色块查找；靶环模式按 max_area 过滤外圈大弧，只留内圈。"""
    thresholds = profile.get("thresholds", THRESHOLDS)
    colors = profile.get("colors")
    max_area = profile.get("max_area", 150000)
    do_merge = profile.get("merge", True)
    try:
        blobs = img.find_blobs(
            thresholds,
            roi=profile["roi"],
            pixels_threshold=profile["min_pixels"],
            area_threshold=profile["min_area"],
            merge=do_merge,
        )
    except Exception:
        return []
    if not blobs:
        return []
    out = []
    for b in blobs:
        if b.area() > max_area:
            continue
        if colors is not None and code_to_color(b.code()) not in colors:
            continue
        out.append(b)
    return out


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

# 系统默认触摸设备 0。失败时只禁用触摸发车，屏幕/视觉继续工作。
touch = None
if TOUCH is not None:
    try:
        touch = TOUCH(0)
    except Exception as error:
        print("touch init failed:", error)
print("TOUCH ready" if touch is not None
      else "TOUCH unavailable: START button is drawn but inactive")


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
reticle_x = RETICLE_X
reticle_y = RETICLE_Y
reticle_region = RETICLE_REGION
flip_seq = 0
FLIP_HMIRROR = False
FLIP_VMIRROR = False
SW_HFLIP = False
SW_VFLIP = False
start_seq = 0
last_start_ms = time.ticks_add(time.ticks_ms(), -START_COOLDOWN_MS)
flash_until = 0
flash_color = (0, 0, 0)
flash_name = ""

os.exitpoint(os.EXITPOINT_ENABLE)

try:
    while True:
        os.exitpoint()
        now = time.ticks_ms()

        # 0. 触摸屏“一键发车”：点中右下角按钮后连发 3 帧，抗 UART 干扰。
        if touch is not None:
            try:
                points = touch.read(1)
            except Exception:
                try:
                    points = touch.read()
                except Exception:
                    points = ()
            for pt in points or ():
                bx, by, bw, bh = START_BUTTON
                if bx <= pt.x < bx + bw and by <= pt.y < by + bh:
                    if time.ticks_diff(now, last_start_ms) >= START_COOLDOWN_MS:
                        for _ in range(3):
                            uart_send(build_frame(TYPE_START, start_seq,
                                                  b"\x01"))
                            start_seq = (start_seq + 1) & 0xFF
                        last_start_ms = now
                    break

        # 1. 接收 ESP 命令并 ACK（保留准星和翻转指令，忽略 0x05 旧配置覆盖）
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
                elif msg_type == TYPE_FLASH and len(payload) >= 1:
                    # 抓取确认：整屏亮物料颜色；payload = color [+ ms LE16]
                    rgb = FLASH_COLORS.get(payload[0])
                    if rgb is not None:
                        duration = 3000
                        if len(payload) >= 3:
                            duration = payload[1] | (payload[2] << 8)
                        duration = max(100, min(10000, duration))
                        flash_color = rgb
                        flash_name = FLASH_NAMES.get(payload[0], "")
                        flash_until = time.ticks_add(now, duration)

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
        if profile is not None:
            try:
                img.draw_rectangle(profile["roi"], color=(70, 70, 70))
            except Exception:
                pass
            blobs = detect_blobs(img, profile)

        tray_circle = None
        blob = None
        if mode == MODE_TRAY:
            if blobs:
                blob = min(blobs,
                           key=lambda b: (b.cx() - TRAY_TARGET_X) ** 2 +
                                         (b.cy() - TRAY_TARGET_Y) ** 2)
            elif TRAY_USE_CIRCLES:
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
        elif mode == MODE_RING:
            # 靶环模式：经过 max_area 过滤后只剩完整内圈，优先选离准星最近的内圈
            if blobs:
                blob = min(blobs,
                           key=lambda b: (b.cx() - reticle_x) ** 2 +
                                         (b.cy() - reticle_y) ** 2)
        else:
            # 物料模式：直接选最大像素色块
            if blobs:
                blob = max(blobs, key=lambda b: b.pixels())

        detected = (blob is not None) or (tray_circle is not None)
        r = 0
        if tray_circle is not None:
            cx = tray_circle.x()
            cy = tray_circle.y()
            r = tray_circle.r()
            area = min(int(math.pi * r * r), 65535)
            w = r * 2
            h = r * 2
            color = COLOR_UNKNOWN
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
            if color == stable_color:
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

        stable = stable_count >= STABLE_FRAMES
        confidence = 0
        if tray_circle is not None:
            confidence = 80
        elif detected and w > 0 and h > 0:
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
            else:
                name, ui_color = COLOR_STYLES.get(color, ("UNKNOWN", (255, 255, 255)))
            if tray_circle is not None:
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
            img.draw_string_advanced(10, 98, 20,
                                     "ALIGNED" if aligned else "ALIGNING...",
                                     color=(0, 255, 0) if aligned else (255, 165, 0))
        else:
            img.draw_string_advanced(10, 8, 24,
                                     "MODE %d  NO TARGET (%d blobs)" % (mode, len(blobs)),
                                     color=(200, 200, 200))
            img.draw_string_advanced(10, 38, 18,
                                     "check THRESHOLDS / ROI / min_area",
                                     color=(150, 150, 150))
        img.draw_string_advanced(10, FRAME_H - 100, 16,
                                 "FLIP H:%d V:%d"
                                 % (flip_state() & 1, (flip_state() >> 1) & 1),
                                 color=(180, 220, 255))
        img.draw_string_advanced(10, FRAME_H - 76, 16,
                                 "blobs:%d" % len(blobs),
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

        # 抓取确认后的全屏颜色闪烁（覆盖所有预览内容）；否则显示预览和发车按钮
        if time.ticks_diff(flash_until, time.ticks_ms()) > 0:
            img.draw_rectangle(0, 0, FRAME_W, FRAME_H,
                               color=flash_color, fill=True)
            img.draw_string_advanced(FRAME_W // 2 - 70, FRAME_H // 2 - 28, 48,
                                     flash_name, color=(255, 255, 255))
        else:
            bx, by, bw, bh = START_BUTTON
            img.draw_rectangle(bx, by, bw, bh, color=(0, 110, 200), fill=True)
            img.draw_rectangle(bx, by, bw, bh, color=(255, 255, 255),
                               thickness=2)
            img.draw_string_advanced(bx + 14, by + 22, 24,
                                     "一键发车 START", color=(255, 255, 255))

        Display.show_image(img)
        time.sleep_ms(2)

except KeyboardInterrupt as error:
    print("user stop:", error)
except BaseException as error:
    print("exception:", error)

finally:
    try:
        if touch is not None:
            touch.deinit()
    except Exception:
        pass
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
