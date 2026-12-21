#!/usr/bin/env python3
"""Makes every picture of the brand from the mascot and the wordmark.

    pip install pillow numpy scipy
    python tools/branding/make_art.py [new-mascot.png]

Run it after changing resources/brand/mascot.png (transparent PNG); the results are committed,
so building Halfstar Studio does not need it. With a file, that picture becomes the mascot.
"""
import pathlib
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = pathlib.Path(__file__).resolve().parents[2]
ICONS, DOCS, MASCOT = ROOT / "resources/icons", ROOT / "docs/images", ROOT / "resources/brand/mascot.png"
PINK, PLUM = (249, 170, 216), (125, 0, 74)      # colours of the mascot: skin and lines


def clean(image):
    """Only the drawing: no loose pixels around it, no empty margin."""
    pixels = np.array(image.convert("RGBA"))
    parts, count = ndimage.label(pixels[..., 3] > 0)
    if count > 1:
        biggest = 1 + np.argmax(ndimage.sum(pixels[..., 3] > 0, parts, range(1, count + 1)))
        pixels[parts != biggest] = 0
    image = Image.fromarray(pixels)
    return image.crop(image.getbbox())


def resized(image, width=None, height=None):
    scale = min((width or 1e9) / image.width, (height or 1e9) / image.height)
    size = round(image.width * scale), round(image.height * scale)
    return image.convert("RGBa").resize(size, Image.LANCZOS).convert("RGBA")    # premultiplied: clean edges


def square(image, size, margin=0.0):
    out = Image.new("RGBA", (size, size))
    small = resized(image, round(size * (1 - 2 * margin)), round(size * (1 - 2 * margin)))
    out.alpha_composite(small, ((size - small.width) // 2, (size - small.height) // 2))
    return out


def pink_wordmark(width, line):
    """The wordmark in the colour of the mascot, with its lines, readable on any desktop."""
    word = resized(Image.open(ICONS / "logo-light.png").convert("RGBA"), width - 2 * line - 4)
    canvas = Image.new("RGBA", (width, word.height + 2 * line + 4))
    canvas.alpha_composite(word, (line + 2, line + 2))
    pixels = np.array(canvas).astype(float)
    colour, alpha = pixels[..., :3], pixels[..., 3:] / 255
    # The letters are white, the star and the sparks are not
    white = np.clip(1 - (colour.max(-1) - colour.min(-1)) / 90, 0, 1)[..., None]
    colour = colour * (1 - white) + np.array(PINK) * white
    distance = ndimage.distance_transform_edt(alpha[..., 0] < 0.5)
    outline = np.clip(line + 0.5 - distance, 0, 1)[..., None]
    both = alpha + outline * (1 - alpha)
    mixed = (colour * alpha + np.array(PLUM) * outline * (1 - alpha)) / np.maximum(both, 1e-6)
    return Image.fromarray(np.dstack([mixed, both * 255]).round().astype(np.uint8))


def splash(mascot):
    """What floats on the desktop while the app starts, at twice its size (see SplashScreen.cpp)."""
    out = Image.new("RGBA", (920, 1000))
    dragon = resized(mascot, height=840)
    out.alpha_composite(dragon, ((out.width - dragon.width) // 2, 0))
    word = pink_wordmark(860, 7)
    out.alpha_composite(word, ((out.width - word.width) // 2, out.height - word.height))
    return out


def beside(mascot, logo, height):
    """Mascot and wordmark on one line."""
    dragon, word = resized(mascot, height=height), resized(Image.open(ICONS / logo).convert("RGBA"), height=round(height * 0.62))
    out = Image.new("RGBA", (dragon.width + height // 9 + word.width, height))
    out.alpha_composite(dragon, (0, 0))
    out.alpha_composite(word, (dragon.width + height // 9, (height - word.height) // 2 + height // 20))
    return out


def main():
    mascot = clean(Image.open(sys.argv[1] if len(sys.argv) > 1 else MASCOT))
    mascot.save(MASCOT)
    square(mascot, 256).save(ICONS / "halfstar.png")
    sizes = [256, 128, 64, 48, 40, 32, 24, 20, 16]
    icons = [square(mascot, s) for s in sizes]
    icons[0].save(ICONS / "halfstar.ico", sizes=[(s, s) for s in sizes], append_images=icons[1:])
    splash(mascot).save(ICONS / "splash.png")
    beside(mascot, "logo-light.png", 240).save(ICONS / "banner-light.png")      # for dark backgrounds
    beside(mascot, "logo-dark.png", 240).save(ICONS / "banner-dark.png")
    square(mascot, 128).save(DOCS / "mascot.png")


if __name__ == "__main__":
    main()
