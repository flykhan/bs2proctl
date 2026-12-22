#!/usr/bin/env python3
"""生成 bs2pro 的原创图标（多尺寸 PNG + SVG）。

设计：圆角方块 + 青蓝渐变 + 三叶风扇。
刻意做成和 THRM（圆形风扇）、msictl（MSI 龙盾）都不一样。
"""
import math
import os

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "resources", "icons")
os.makedirs(OUT, exist_ok=True)

SIZES = [16, 22, 24, 32, 48, 64, 128, 256, 512]


def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def gradient(size, top, bottom):
    """垂直渐变。"""
    img = Image.new("RGB", (1, size))
    for y in range(size):
        img.putpixel((0, y), lerp(top, bottom, y / max(1, size - 1)))
    return img.resize((size, size), Image.BILINEAR)


def rounded_mask(size, radius):
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, size - 1, size - 1], radius=radius, fill=255)
    return mask


def draw_fan(size, ss=4):
    """在 4 倍分辨率上画风扇，再缩小抗锯齿。"""
    s = size * ss
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    cx = cy = s / 2
    hub = s * 0.085
    blade_len = s * 0.34
    blade_w = s * 0.115

    # 三片扇叶，每片是一条从中心伸出的弧形。
    for i in range(3):
        angle = math.radians(i * 120 - 90)
        # 扇叶用多边形近似：根部窄、尖端宽，带一点后掠。
        pts = []
        steps = 24
        for k in range(steps + 1):
            t = k / steps
            r = hub * 0.6 + t * (blade_len - hub * 0.6)
            # 后掠：角度随半径增加而偏移
            sweep = math.radians(28) * t * t
            half = blade_w * (0.35 + 0.65 * t) / 2
            a = angle + sweep
            pts.append((cx + r * math.cos(a) - half * math.sin(a),
                        cy + r * math.sin(a) + half * math.cos(a)))
        for k in range(steps, -1, -1):
            t = k / steps
            r = hub * 0.6 + t * (blade_len - hub * 0.6)
            sweep = math.radians(28) * t * t
            half = blade_w * (0.35 + 0.65 * t) / 2
            a = angle + sweep
            pts.append((cx + r * math.cos(a) + half * math.sin(a),
                        cy + r * math.sin(a) - half * math.cos(a)))
        d.polygon(pts, fill=(255, 255, 255, 255))

    # 中心轴。
    d.ellipse([cx - hub, cy - hub, cx + hub, cy + hub], fill=(13, 15, 19, 255))
    d.ellipse([cx - hub * 0.45, cy - hub * 0.45, cx + hub * 0.45, cy + hub * 0.45],
              fill=(255, 255, 255, 235))

    return img.resize((size, size), Image.LANCZOS)


def make_icon(size):
    radius = max(2, int(size * 0.22))
    bg = gradient(size, (45, 212, 191), (56, 189, 248)).convert("RGBA")
    bg.putalpha(rounded_mask(size, radius))

    fan = draw_fan(size)
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(bg, (0, 0), bg)
    out.alpha_composite(fan)
    return out


def main():
    for s in SIZES:
        make_icon(s).save(os.path.join(OUT, f"bs2pro-{s}.png"))
    make_icon(512).save(os.path.join(OUT, "bs2pro.png"))
    print("已生成:", ", ".join(f"{s}px" for s in SIZES))


if __name__ == "__main__":
    main()
