"""Genera app/resultados.ico: balón sobre un campo de fútbol con un marcador.
Iconos en formato BMP de 32 bits (Windows CE no entiende iconos PNG).
Uso: python3 herramientas/icono.py"""
import math, struct
from PIL import Image, ImageDraw, ImageFont

G = 1024  # se dibuja grande y se reduce

def dibuja(marcador):
    im = Image.new("RGBA", (G, G), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    m = 24
    # campo con franjas
    campo = Image.new("RGBA", (G, G))
    dc = ImageDraw.Draw(campo)
    for i in range(8):
        c = (34, 150, 70) if i % 2 == 0 else (28, 130, 60)
        dc.rectangle([0, i * G // 8, G, (i + 1) * G // 8], fill=c)
    mask = Image.new("L", (G, G), 0)
    ImageDraw.Draw(mask).rounded_rectangle([m, m, G - m, G - m], radius=200, fill=255)
    im.paste(campo, (0, 0), mask)
    # lineas del campo
    w = 18
    d.ellipse([G/2 - 250, G/2 - 250 + 60, G/2 + 250, G/2 + 250 + 60], outline=(235, 245, 235), width=w)
    d.line([m + 40, G/2 + 60, G - m - 40, G/2 + 60], fill=(235, 245, 235), width=w)
    # balón
    cx, cy, r = G / 2, G / 2 + 60, 300 if marcador else 380
    if not marcador: cy = G / 2
    d.ellipse([cx - r - 6, cy - r + 14, cx + r + 6, cy + r + 34], fill=(0, 60, 20, 120))  # sombra
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(252, 252, 252), outline=(40, 40, 40), width=int(r * 0.06))
    n = (25, 25, 25)
    pent = []
    for i in range(5):
        a = -math.pi / 2 + i * 2 * math.pi / 5
        b = a + math.pi / 5
        p = (cx + math.cos(a) * r * 0.36, cy + math.sin(a) * r * 0.36)
        pent.append(p)
        d.line([p, (cx + math.cos(a) * r * 0.97, cy + math.sin(a) * r * 0.97)], fill=(70, 70, 70), width=int(r * 0.03))
        parche = [(cx + math.cos(b - 0.38) * r * 0.99, cy + math.sin(b - 0.38) * r * 0.99),
                  (cx + math.cos(b) * r * 0.74, cy + math.sin(b) * r * 0.74),
                  (cx + math.cos(b + 0.38) * r * 0.99, cy + math.sin(b + 0.38) * r * 0.99)]
        d.polygon(parche, fill=n)
    d.polygon(pent, fill=n)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(40, 40, 40), width=int(r * 0.07))
    if marcador:  # marcador arriba
        d.rounded_rectangle([150, 70, G - 150, 290], radius=50, fill=(15, 18, 24), outline=(255, 140, 30), width=16)
        try:
            f = ImageFont.truetype("DejaVuSans-Bold.ttf", 175)
        except OSError:
            f = ImageFont.load_default()
        t = "2-1"
        bb = d.textbbox((0, 0), t, font=f)
        d.text(((G - (bb[2] - bb[0])) / 2 - bb[0], 180 - (bb[3] - bb[1]) / 2 - bb[1]), t, font=f, fill=(255, 200, 60))
    return im

def bmp_entry(im):
    s = im.size[0]
    px = im.load()
    xor = bytearray()
    for y in range(s - 1, -1, -1):
        for x in range(s):
            r, g, b, a = px[x, y]
            xor += bytes((b, g, r, a))
    fila = ((s + 31) // 32) * 4
    andm = bytearray()
    for y in range(s - 1, -1, -1):
        bits = bytearray(fila)
        for x in range(s):
            if px[x, y][3] < 128:
                bits[x // 8] |= 0x80 >> (x % 8)
        andm += bits
    cab = struct.pack("<IiiHHIIiiII", 40, s, s * 2, 1, 32, 0, len(xor) + len(andm), 0, 0, 0, 0)
    return cab + bytes(xor) + bytes(andm)

grande, pequeno = dibuja(True), dibuja(False)
tam = [16, 24, 32, 48, 64, 128]
datos = [bmp_entry((grande if s >= 48 else pequeno).resize((s, s), Image.LANCZOS)) for s in tam]
out = struct.pack("<HHH", 0, 1, len(tam))
off = 6 + 16 * len(tam)
for s, b in zip(tam, datos):
    out += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(b), off)
    off += len(b)
out += b"".join(datos)
open("app/resultados.ico", "wb").write(out)
grande.resize((256, 256), Image.LANCZOS).save("docs/icono.png")
# iconos de la app Android
import os
for carpeta, s in [("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)]:
    os.makedirs(f"android/res/mipmap-{carpeta}", exist_ok=True)
    grande.resize((s, s), Image.LANCZOS).save(f"android/res/mipmap-{carpeta}/ic.png")
print("app/resultados.ico", len(out), "bytes")
