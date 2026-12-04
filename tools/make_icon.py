"""Gera o ícone do programa (resources/laudoviewer.ico e .png): quadrado escuro arredondado com um corte axial
estilizado (corpo, coluna e órgãos) e uma lupa laranja de medida. Uso: python3 tools/make_icon.py"""
import os
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(__file__), "..", "resources")
S = 1024  # desenha grande e reduz (antisserrilhado)


def draw():
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((24, 24, S - 24, S - 24), radius=190, fill=(28, 30, 36, 255), outline=(255, 140, 0, 255), width=36)
    # corpo (elipse) em tons de cinza, como um corte de TC
    d.ellipse((150, 250, 874, 790), fill=(205, 205, 205, 255))
    d.ellipse((190, 290, 834, 750), fill=(120, 120, 124, 255))
    # fígado à esquerda da imagem e baço à direita
    d.polygon([(220, 470), (260, 360), (380, 320), (520, 330), (560, 380), (470, 470), (380, 600), (290, 640),
               (230, 580)], fill=(170, 170, 173, 255))
    d.ellipse((640, 380, 770, 520), fill=(160, 160, 163, 255))
    # coluna (vértebra) e aorta
    d.ellipse((450, 590, 574, 720), fill=(250, 250, 250, 255))
    d.ellipse((560, 520, 620, 580), fill=(235, 235, 235, 255))
    # lupa de medida
    d.ellipse((520, 470, 840, 790), outline=(255, 140, 0, 255), width=46)
    d.line((800, 760, 930, 890), fill=(255, 140, 0, 255), width=70)
    d.line((585, 630, 775, 630), fill=(255, 200, 80, 255), width=22)
    return im


def main():
    os.makedirs(OUT, exist_ok=True)
    big = draw()
    big.resize((256, 256), Image.LANCZOS).save(os.path.join(OUT, "laudoviewer.png"))
    sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    big.resize((256, 256), Image.LANCZOS).save(os.path.join(OUT, "laudoviewer.ico"), sizes=sizes)


if __name__ == "__main__":
    main()
