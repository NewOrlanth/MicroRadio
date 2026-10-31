"""Genere src/icons/on.ico et off.ico (symbole « ((•)) ») sans dependance externe."""
import math
import os
import struct

SIZES = [16, 20, 24, 32, 40, 48]  # tailles utiles en barre des taches (100 a 300 %)
SS = 4  # sur-echantillonnage pour l'anticrenelage

THEMES = {
    "on": ((0xE8, 0x5A, 0x1C), (0xFF, 0xFF, 0xFF)),
    "off": ((0x70, 0x70, 0x70), (0xC8, 0xC8, 0xC8)),
}


def glyph(x, y, s):
    """Vrai si (x, y), en pixels d'une icone de taille s, est dans le symbole."""
    cx, cy = s / 2, s / 2
    dx, dy = x - cx, y - cy
    r = math.hypot(dx, dy)
    if r <= 0.085 * s:
        return True
    ang = abs(math.degrees(math.atan2(dy, abs(dx))))
    if ang > 42:
        return False
    th = max(0.065 * s, 1.0)
    for radius in (0.2 * s, 0.33 * s):
        if abs(r - radius) <= th / 2:
            return True
    return False


def render(s, bg, fg):
    pixels = []  # lignes du haut vers le bas, BGRA
    for py in range(s):
        row = []
        for px in range(s):
            cov_bg = cov_fg = 0
            for sy in range(SS):
                for sx in range(SS):
                    x = px + (sx + 0.5) / SS
                    y = py + (sy + 0.5) / SS
                    if math.hypot(x - s / 2, y - s / 2) <= s * 0.48:
                        cov_bg += 1
                        if glyph(x, y, s):
                            cov_fg += 1
            n = SS * SS
            a = cov_bg / n
            if cov_bg:
                t = cov_fg / cov_bg
                c = [round(bg[i] * (1 - t) + fg[i] * t) for i in range(3)]
            else:
                c = [0, 0, 0]
            row.append(bytes((c[2], c[1], c[0], round(a * 255))))
        pixels.append(b"".join(row))
    return pixels


def bmp_entry(s, rows):
    header = struct.pack("<IiiHHIIiiII", 40, s, s * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    xor = b"".join(reversed(rows))
    mask_row = ((s + 31) // 32) * 4
    return header + xor + bytes(mask_row * s)


def write_ico(path, bg, fg):
    images = [bmp_entry(s, render(s, bg, fg)) for s in SIZES]
    out = struct.pack("<HHH", 0, 1, len(SIZES))
    offset = 6 + 16 * len(SIZES)
    for s, data in zip(SIZES, images):
        d = 0 if s == 256 else s
        out += struct.pack("<BBBBHHII", d, d, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    with open(path, "wb") as f:
        f.write(out + b"".join(images))


if __name__ == "__main__":
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "icons")
    os.makedirs(root, exist_ok=True)
    for name, (bg, fg) in THEMES.items():
        write_ico(os.path.join(root, name + ".ico"), bg, fg)
        print("ecrit", name + ".ico")
