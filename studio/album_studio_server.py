#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
STM32 Album Studio — 电子相册现代化上位机后端服务 (v4.1)
==========================================================
- 零额外 Web 框架依赖：仅需 Python 标准库 + pyserial + Pillow
- 提供双页面路由：
  * /         -> STM32 Album Studio 相册控制台 (index.html)
  * /serial   -> 串口后端与协议调试台 (serial_console.html)
- 完整支持 GB2312 文本 / HEX 原始帧收发、收发字节统计、MIRROR 大端 RGB565 帧解析、24位 BMP 转换
"""

import base64
import json
import os
import re
import struct
import threading
import time
import webbrowser
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from urllib.parse import urlparse

import serial
import serial.tools.list_ports
from PIL import Image, ImageOps

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
HOST = "127.0.0.1"
PORT = 8765

MIRROR_HEADER = b"\xAA\x55"
MIRROR_FOOTER = b"\x55\xAA"


class SerialBridge:
    def __init__(self):
        self.ser = None
        self.running = False
        self.lock = threading.Lock()
        self.logs = deque(maxlen=800)
        self.log_seq = 0
        self.started_at = time.time()

        self.tx_bytes = 0
        self.rx_bytes = 0
        self.tx_frames = 0
        self.rx_frames = 0
        self.mirror_frames = 0
        self.last_error = ""

        self._mirror_collecting = False
        self._mirror_buf = b""
        self._mirror_w = 240
        self._mirror_h = 320
        self.latest_mirror_b64 = None
        self.latest_mirror_ts = 0
        self.latest_mirror_size = (240, 320)
        self.latest_mirror_payload_bytes = 0
        self.latest_mirror_decode_ms = 0

    def _append_log(self, direction, text, raw_bytes=b""):
        now = time.time()
        ms = int((now - int(now)) * 1000)
        ts = f"{time.strftime('%H:%M:%S', time.localtime(now))}.{ms:03d}"
        hex_str = " ".join(f"{b:02X}" for b in raw_bytes[:128]) if raw_bytes else ""
        with self.lock:
            self.log_seq += 1
            self.logs.append({
                "id": self.log_seq,
                "ts": ts,
                "dir": direction,
                "text": text,
                "hex": hex_str,
                "len": len(raw_bytes) if raw_bytes else len(text.encode("gb2312", errors="replace")),
            })

    def clear_logs(self):
        with self.lock:
            self.logs.clear()

    def list_ports(self):
        return [
            {"device": p.device, "desc": p.description, "hwid": p.hwid}
            for p in serial.tools.list_ports.comports()
        ]

    def status(self):
        is_open = bool(self.ser and self.ser.is_open)
        return {
            "connected": is_open,
            "port": self.ser.port if is_open else "",
            "baud": self.ser.baudrate if is_open else 115200,
            "mirror_ts": self.latest_mirror_ts,
            "mirror_w": self.latest_mirror_size[0],
            "mirror_h": self.latest_mirror_size[1],
            "mirror_payload_bytes": self.latest_mirror_payload_bytes,
            "mirror_decode_ms": self.latest_mirror_decode_ms,
            "tx_bytes": self.tx_bytes,
            "rx_bytes": self.rx_bytes,
            "tx_frames": self.tx_frames,
            "rx_frames": self.rx_frames,
            "mirror_frames": self.mirror_frames,
            "uptime_s": int(time.time() - self.started_at),
            "log_count": len(self.logs),
            "last_error": self.last_error,
            "host": f"{HOST}:{PORT}",
        }

    def connect(self, port, baud=115200):
        self.disconnect()
        self.ser = serial.Serial(port, int(baud), timeout=0.2)
        self.running = True
        self.last_error = ""
        self._append_log("sys", f"已连接串口 {port} ({baud} bps, 8N1, GB2312)")
        threading.Thread(target=self._reader_loop, daemon=True).start()
        return self.status()

    def disconnect(self):
        self.running = False
        time.sleep(0.15)
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
            self.ser = None
            self._append_log("sys", "串口已断开")
        return self.status()

    def send(self, cmd, line_ending="\r\n", is_hex=False):
        if not self.ser or not self.ser.is_open:
            raise RuntimeError("串口未连接")
        if is_hex:
            cleaned = re.sub(r"[^0-9a-fA-F]", "", cmd)
            if len(cleaned) % 2 != 0 or not cleaned:
                raise ValueError("HEX 字符串长度必须为偶数且非空")
            payload = bytes.fromhex(cleaned)
            display = " ".join(f"{b:02X}" for b in payload)
        else:
            clean = cmd.strip()
            if clean.startswith("镜像"):
                self._mirror_buf = b""
                self._mirror_collecting = False
            payload = (clean + line_ending).encode("gb2312", errors="replace")
            display = clean

        with self.lock:
            self.ser.write(payload)
            self.tx_bytes += len(payload)
            self.tx_frames += 1
        self._append_log("tx", display, payload)

    def get_logs(self, since_id=0):
        with self.lock:
            items = [item for item in self.logs if item["id"] > since_id]
        return {"items": items, "last_id": self.log_seq}

    def _reader_loop(self):
        text_buf = b""
        while self.running and self.ser and self.ser.is_open:
            try:
                chunk = self.ser.read(512)
                if not chunk:
                    time.sleep(0.03)
                    continue
                self.rx_bytes += len(chunk)

                if not self._mirror_collecting and MIRROR_HEADER in chunk:
                    hidx = chunk.find(MIRROR_HEADER)
                    prefix = text_buf + chunk[:hidx]
                    text_buf = b""
                    if prefix:
                        txt = prefix.decode("gb2312", errors="replace")
                        m = re.search(r"(\d+)\s+(\d+)", txt)
                        if m:
                            self._mirror_w = int(m.group(1))
                            self._mirror_h = int(m.group(2))
                        for ln in txt.splitlines():
                            if ln.strip():
                                self.rx_frames += 1
                                self._append_log("rx", ln.strip(), ln.encode("gb2312", errors="replace"))
                    self._mirror_collecting = True
                    self._mirror_buf = chunk[hidx:]
                    self._try_decode_mirror()
                elif self._mirror_collecting:
                    self._mirror_buf += chunk
                    self._try_decode_mirror()
                else:
                    text_buf += chunk
                    if b"\n" in text_buf:
                        lines = text_buf.split(b"\n")
                        text_buf = lines.pop()
                        for raw_ln in lines:
                            s = raw_ln.decode("gb2312", errors="replace").strip()
                            if s:
                                self.rx_frames += 1
                                self._append_log("rx", s, raw_ln + b"\n")
            except Exception as exc:
                self.last_error = str(exc)
                self._append_log("err", f"串口读取异常: {exc}")
                self.disconnect()
                break

    def _try_decode_mirror(self):
        buf = self._mirror_buf
        idx = buf.find(MIRROR_HEADER)
        if idx < 0:
            return
        if idx > 0:
            buf = buf[idx:]
        if len(buf) < 8:
            return
        payload_len = struct.unpack(">I", buf[2:6])[0]
        total = 8 + payload_len
        if len(buf) < total:
            return

        pixel_data = buf[6 : 6 + payload_len]
        remaining = buf[total:]
        self._mirror_collecting = False
        self._mirror_buf = b""

        t0 = time.perf_counter()
        try:
            w, h = self._mirror_w, self._mirror_h
            img = Image.new("RGB", (w, h))
            px = img.load()
            for y in range(h):
                for x in range(w):
                    off = (y * w + x) * 2
                    if off + 1 >= len(pixel_data):
                        break
                    rgb565 = struct.unpack(">H", pixel_data[off : off + 2])[0]
                    r = ((rgb565 >> 11) & 0x1F) << 3
                    g = ((rgb565 >> 5) & 0x3F) << 2
                    b = (rgb565 & 0x1F) << 3
                    px[x, y] = (r, g, b)

            out = BytesIO()
            img.save(out, format="PNG")
            self.latest_mirror_b64 = base64.b64encode(out.getvalue()).decode("ascii")
            self.latest_mirror_ts = int(time.time() * 1000)
            self.latest_mirror_size = (w, h)
            self.latest_mirror_payload_bytes = payload_len
            self.latest_mirror_decode_ms = int((time.perf_counter() - t0) * 1000)
            self.mirror_frames += 1
            self._append_log("sys", f"MIRROR 帧解析完成 ({w}x{h}, {payload_len} B, {self.latest_mirror_decode_ms} ms)")
        except Exception as exc:
            self.last_error = str(exc)
            self._append_log("err", f"MIRROR 解码失败: {exc}")

        if remaining:
            for ln in remaining.decode("gb2312", errors="replace").splitlines():
                if ln.strip():
                    self.rx_frames += 1
                    self._append_log("rx", ln.strip(), ln.encode("gb2312", errors="replace"))


bridge = SerialBridge()


def convert_to_stm32_bmp(raw_bytes, mode="cover", width=240, height=320):
    img = Image.open(BytesIO(raw_bytes))
    img = ImageOps.exif_transpose(img).convert("RGB")
    if mode == "cover":
        img = ImageOps.fit(img, (width, height), method=Image.Resampling.LANCZOS)
    elif mode == "contain":
        canvas = Image.new("RGB", (width, height), (0, 0, 0))
        img.thumbnail((width, height), Image.Resampling.LANCZOS)
        ox = (width - img.width) // 2
        oy = (height - img.height) // 2
        canvas.paste(img, (ox, oy))
        img = canvas
    else:
        img = img.resize((width, height), Image.Resampling.LANCZOS)

    out_bmp = BytesIO()
    img.save(out_bmp, format="BMP")
    out_png = BytesIO()
    img.save(out_png, format="PNG")
    return out_bmp.getvalue(), out_png.getvalue(), img.size


class StudioHandler(BaseHTTPRequestHandler):
    def log_message(self, format, *args):
        pass

    def _send_file(self, filename, content_type="text/html; charset=utf-8"):
        fpath = os.path.join(BASE_DIR, filename)
        if not os.path.exists(fpath):
            self.send_error(404, f"{filename} not found")
            return
        with open(fpath, "rb") as f:
            data = f.read()
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _send_json(self, obj, code=200):
        data = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _read_json(self):
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length) if length > 0 else b"{}"
        return json.loads(body.decode("utf-8"))

    def do_GET(self):
        parsed = urlparse(self.path)
        path = parsed.path

        if path in ("/", "/index.html"):
            self._send_file("index.html")
            return

        if path in ("/serial", "/serial_console.html"):
            self._send_file("serial_console.html")
            return

        if path == "/api/ports":
            self._send_json({"ports": bridge.list_ports()})
            return

        if path in ("/api/status", "/api/metrics"):
            self._send_json(bridge.status())
            return

        if path == "/api/logs":
            m = re.search(r"since=(\d+)", parsed.query)
            since = int(m.group(1)) if m else 0
            self._send_json(bridge.get_logs(since))
            return

        if path == "/api/mirror":
            self._send_json({
                "ts": bridge.latest_mirror_ts,
                "width": bridge.latest_mirror_size[0],
                "height": bridge.latest_mirror_size[1],
                "payload_bytes": bridge.latest_mirror_payload_bytes,
                "decode_ms": bridge.latest_mirror_decode_ms,
                "image": bridge.latest_mirror_b64,
            })
            return

        self.send_error(404)

    def do_POST(self):
        parsed = urlparse(self.path)
        path = parsed.path
        try:
            data = self._read_json()
        except Exception as exc:
            self._send_json({"ok": False, "error": str(exc)}, 400)
            return

        try:
            if path == "/api/connect":
                st = bridge.connect(data.get("port", ""), data.get("baud", 115200))
                self._send_json({"ok": True, "status": st})
                return

            if path == "/api/disconnect":
                st = bridge.disconnect()
                self._send_json({"ok": True, "status": st})
                return

            if path in ("/api/send", "/api/send_raw"):
                bridge.send(
                    data.get("cmd", ""),
                    line_ending=data.get("line_ending", "\r\n"),
                    is_hex=bool(data.get("is_hex", False)),
                )
                self._send_json({"ok": True})
                return

            if path == "/api/clear_logs":
                bridge.clear_logs()
                self._send_json({"ok": True})
                return

            if path == "/api/convert-bmp":
                b64 = data.get("data", "")
                if "," in b64:
                    b64 = b64.split(",", 1)[1]
                raw = base64.b64decode(b64)
                mode = data.get("mode", "cover")
                bmp_bytes, png_bytes, size = convert_to_stm32_bmp(raw, mode=mode)
                self._send_json({
                    "ok": True,
                    "width": size[0],
                    "height": size[1],
                    "size_bytes": len(bmp_bytes),
                    "bmp_b64": base64.b64encode(bmp_bytes).decode("ascii"),
                    "preview_b64": base64.b64encode(png_bytes).decode("ascii"),
                })
                return

            self.send_error(404)
        except Exception as exc:
            self._send_json({"ok": False, "error": str(exc)}, 500)


def main():
    server = ThreadingHTTPServer((HOST, PORT), StudioHandler)
    url = f"http://{HOST}:{PORT}"
    print(f"STM32 Album Studio 已启动:")
    print(f"  相册工作台 : {url}/")
    print(f"  串口后端台 : {url}/serial")
    print("按 Ctrl+C 停止服务")
    threading.Timer(0.8, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n正在关闭服务...")
        bridge.disconnect()
        server.server_close()


if __name__ == "__main__":
    main()
