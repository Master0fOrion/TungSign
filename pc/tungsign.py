"""TungSign for Windows - receives handwritten signatures from the TungSign app on a Palm OS 5 handheld.

Each signature is smoothed, saved as a transparent PNG and copied to the clipboard (PNG + bitmap),
ready to paste into Word, a PDF editor or an image.
  Palm -> PC  'G' w(2) h(2) pen(1) ink(1) n(2) (x(2) y(2))*n      x = -1 ends a stroke; native T3 coordinates
  PC -> Palm  'g' len(1) text      result shown on the Palm ('!' first = error)

  TungSign.exe              tray icon;  TungSign.exe --console  no tray
Settings (%APPDATA%\TungSign\config.json): folder (where PNGs go), clipboard (true/false), bt_port.
"""
import ctypes
import io
import math
import os
import struct
import sys
import time

from PIL import Image, ImageDraw

import palmlink

INK = [(25, 40, 140), (12, 12, 18)]       # blue, black
PEN = [1.6, 2.4, 3.6]                     # base width in Palm pixels: fine, medium, bold
SCALE = 3                                 # PNG: 3 pixels per Palm pixel
SS = 4                                    # supersampling


def parse(body):
    w, h, pen, ink, n = struct.unpack(">HHBBH", body[:8])
    pts = struct.unpack(f">{2 * n}h", body[8:8 + 4 * n])
    strokes, cur = [], []
    for i in range(0, len(pts), 2):
        x, y = pts[i], pts[i + 1]
        if x == -1:
            if cur:
                strokes.append(cur)
            cur = []
        else:
            cur.append((float(x), float(y)))
    if cur:
        strokes.append(cur)
    return w, h, min(pen, 2), min(ink, 1), strokes


def denoise(pts, min_d=2.5):
    """Remove the integer "staircase": thin out close points, then a moving average."""
    q = [pts[0]]
    for p in pts[1:]:
        if math.dist(p, q[-1]) >= min_d:
            q.append(p)
    if q[-1] != pts[-1]:
        q.append(pts[-1])
    for _ in range(2):
        q = [q[0]] + [((q[i - 1][0] + 2 * q[i][0] + q[i + 1][0]) / 4, (q[i - 1][1] + 2 * q[i][1] + q[i + 1][1]) / 4)
                      for i in range(1, len(q) - 1)] + [q[-1]] if len(q) > 2 else q
    return q


def smooth(pts, step=0.5):
    """Catmull-Rom spline through the points, ~step Palm pixels apart."""
    pts = denoise(pts)
    if len(pts) < 3:
        return pts
    p = [pts[0]] + pts + [pts[-1]]
    out = []
    for i in range(1, len(p) - 2):
        p0, p1, p2, p3 = p[i - 1], p[i], p[i + 1], p[i + 2]
        k = max(1, int(math.dist(p1, p2) / step))
        for j in range(k):
            t = j / k
            t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * (2 * p1[c] + (-p0[c] + p2[c]) * t + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * t2
                                    + (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * t3) for c in (0, 1)))
    out.append(p[-2])
    return out


def render(body):
    w, h, pen, ink, strokes = parse(body)
    if not strokes:
        return None
    k = SCALE * SS
    img = Image.new("L", (w * k, h * k), 0)
    d = ImageDraw.Draw(img)
    base = PEN[pen]
    for s in strokes:
        # speed -> width (faster is thinner, like a real pen)
        pts = smooth(s)
        width = base
        for i, (x, y) in enumerate(pts):
            if i:
                v = math.dist(pts[i - 1], (x, y))
                target = base * max(0.55, 1.15 - v * 0.35)
                width += (target - width) * 0.25
            r = width * k / 2
            d.ellipse((x * k - r, y * k - r, x * k + r, y * k + r), fill=255)
            if i:
                d.line((pts[i - 1][0] * k, pts[i - 1][1] * k, x * k, y * k), fill=255, width=max(1, int(2 * r)))
    box = img.getbbox()
    if not box:
        return None
    m = 6 * k
    box = (max(0, box[0] - m), max(0, box[1] - m), min(img.width, box[2] + m), min(img.height, box[3] + m))
    a = img.crop(box).resize(((box[2] - box[0]) // SS, (box[3] - box[1]) // SS), Image.LANCZOS)
    out = Image.new("RGBA", a.size, INK[ink] + (0,))
    out.putalpha(a)
    return out


# ---------- clipboard: PNG (transparent) + DIB (white background, for older programs) ----------
def to_clipboard(img):
    u32, k32 = ctypes.windll.user32, ctypes.windll.kernel32
    k32.GlobalAlloc.restype = ctypes.c_void_p
    k32.GlobalAlloc.argtypes = [ctypes.c_uint, ctypes.c_size_t]
    k32.GlobalLock.restype = ctypes.c_void_p
    k32.GlobalLock.argtypes = [ctypes.c_void_p]
    k32.GlobalUnlock.argtypes = [ctypes.c_void_p]
    u32.SetClipboardData.restype = ctypes.c_void_p
    u32.SetClipboardData.argtypes = [ctypes.c_uint, ctypes.c_void_p]
    u32.RegisterClipboardFormatW.restype = ctypes.c_uint
    u32.OpenClipboard.argtypes = [ctypes.c_void_p]

    def put(fmt, data):
        hm = k32.GlobalAlloc(0x0002, len(data))          # GMEM_MOVEABLE
        p = k32.GlobalLock(hm)
        ctypes.memmove(p, data, len(data))
        k32.GlobalUnlock(hm)
        u32.SetClipboardData(fmt, hm)

    png = io.BytesIO()
    img.save(png, "PNG")
    white = Image.new("RGB", img.size, (255, 255, 255))
    white.paste(img, mask=img.split()[3])
    bmp = io.BytesIO()
    white.save(bmp, "BMP")
    for _ in range(10):
        if u32.OpenClipboard(None):
            break
        time.sleep(0.05)
    else:
        raise OSError("clipboard is busy")
    try:
        u32.EmptyClipboard()
        put(8, bmp.getvalue()[14:])                      # CF_DIB: BMP without the file header
        put(u32.RegisterClipboardFormatW("PNG"), png.getvalue())
    finally:
        u32.CloseClipboard()


class TungSign:
    NAME, CREATOR, VER_MASK, VER_VAL = "TungSign", "PCsg", 0xC0, 0x40

    def __init__(self):
        self.log = palmlink.Log(self.NAME)
        pics = os.path.join(os.path.expanduser("~"), "Pictures", "TungSign")
        self.cfg, self.cfg_path = palmlink.load_config(self.NAME, {"folder": pics, "clipboard": True, "bt_port": ""})

    def folder(self):
        d = os.path.expandvars(os.path.expanduser(self.cfg["folder"]))
        os.makedirs(d, exist_ok=True)
        return d

    def handle(self, body):
        """Save one signature; return the text for the Palm ('!' first = error)."""
        try:
            img = render(body)
            if img is None:
                return "!Empty signature."
            name = time.strftime("sign_%Y%m%d_%H%M%S.png")
            img.save(os.path.join(self.folder(), name))
            clip = False
            if self.cfg.get("clipboard", True):
                try:
                    to_clipboard(img)
                    clip = True
                except OSError as e:
                    self.log(f"clipboard: {e}")
            self.log(f"signature saved: {name} {img.size}, clipboard: {'yes' if clip else 'no'}")
            return f"Saved on PC: {name}" + ("\nCopied to clipboard." if clip else "")
        except Exception as e:          # noqa: BLE001 - report to the Palm, keep the link
            self.log(f"signature error: {e!r}")
            return f"!PC error: {e}"[:70]

    def on_connect(self, link):
        pass

    def on_packet(self, link, typ, body):
        if typ == "G":
            msg = self.handle(body).encode("latin-1", "replace")[:79]
            link.write(palmlink.SYNC + b"g" + bytes([len(msg)]) + msg)

    def on_tick(self, link):
        pass


if __name__ == "__main__":
    app = TungSign()
    import pystray
    palmlink.run(app, [pystray.MenuItem("Open signatures folder", lambda: os.startfile(app.folder()), default=True)])
