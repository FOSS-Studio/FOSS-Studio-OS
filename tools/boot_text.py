#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
"""Gera system/dds/boot_text.h: o nome da tela de boot como mascara de 8 bits (Inter SemiBold).

So precisa rodar de novo se o texto ou a fonte mudarem; o .h fica no repositorio. Requer Pillow.
"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEXT, WIDTH = "FOSS-Studio", 640

font = ImageFont.truetype(os.path.join(ROOT, "system/fonts/Inter-SemiBold.ttf"), 200)
x0, y0, x1, y1 = font.getbbox(TEXT)
im = Image.new("L", (x1 - x0, y1 - y0), 0)
ImageDraw.Draw(im).text((-x0, -y0), TEXT, font=font, fill=255)
im = im.resize((WIDTH, round(im.height * WIDTH / im.width)), Image.LANCZOS)
data = im.tobytes()

with open(os.path.join(ROOT, "system/dds/boot_text.h"), "w") as f:
    f.write("// Gerado por tools/boot_text.py (\"%s\", Inter SemiBold). Nao editar.\n#pragma once\n#include <stdint.h>\n\n" % TEXT)
    f.write("constexpr uint32_t kBootTextW = %d, kBootTextH = %d;\n" % im.size)
    f.write("static const uint8_t kBootText[kBootTextW * kBootTextH] = {\n")
    for i in range(0, len(data), 32):
        f.write(",".join(str(b) for b in data[i:i + 32]) + ",\n")
    f.write("};\n")
