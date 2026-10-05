"""Google Play phone screenshots: a caption over each app capture, 1080 x 1920.
    python mobile/store/tools/frames.py <captures dir> mobile/store/screenshots
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
W, H = 1080, 1920
BOLD = 'C:/Windows/Fonts/segoeuib.ttf'
REG = 'C:/Windows/Fonts/segoeui.ttf'
title_font = ImageFont.truetype(BOLD, 74)
sub_font = ImageFont.truetype(REG, 38)
BLUE = (10, 132, 255)

CAPTIONS = [
    ('1-status', 'Your GLYPH at a glance', 'Battery, GPS, temperature and health,\nlive over Bluetooth.'),
    ('2-comms', 'Message your team\nwith no signal', None),
    ('3-route', 'Plan a route,\nsend it to GLYPH', None),
    ('4-map', 'Maps that work offline', 'Save an area, or a band along your route.'),
    ('5-files', 'Books on the e-ink screen', 'Classics included, or send your own\nEPUB or TXT.'),
    ('6-control', 'Every setting in one place', 'Team key, pairing, power modes\nand repeater.'),
    ('7-install', 'Install firmware over USB-C', 'Straight from your phone.\nNo computer needed.'),
]
SUBS = {
    '2-comms': 'LoRa radio between GLYPHs, encrypted for\nyour team, with "sent" and "heard".',
    '3-route': 'It appears whole on the e-ink map,\nwith the contour lines of the terrain.',
}


def background():
    bg = Image.new('RGB', (W, H), (4, 6, 10))
    glow = Image.new('RGB', (W, H), (0, 0, 0))
    d = ImageDraw.Draw(glow)
    d.ellipse((W / 2 - 620, 900, W / 2 + 620, 2300), fill=(10, 60, 140))
    glow = glow.filter(ImageFilter.GaussianBlur(220))
    return Image.blend(bg, glow, 0.55)


for i, (name, title, sub) in enumerate(CAPTIONS):
    sub = sub or SUBS[name]
    img = background()
    d = ImageDraw.Draw(img)
    y = 92
    d.text((W / 2, y), title, font=title_font, fill='white', anchor='ma', align='center', spacing=10)
    tb = d.multiline_textbbox((W / 2, y), title, font=title_font, anchor='ma', align='center', spacing=10)
    d.multiline_text((W / 2, tb[3] + 26), sub, font=sub_font, fill=(170, 182, 200), anchor='ma', align='center', spacing=10)
    sb = d.multiline_textbbox((W / 2, tb[3] + 26), sub, font=sub_font, anchor='ma', align='center', spacing=10)
    # the capture, rounded, with a thin edge, in the room left under the text
    shot = Image.open(os.path.join(src, name + '.png')).convert('RGB')
    sh = H - 70 - (sb[3] + 56)
    sw = round(shot.width * sh / shot.height)
    shot = shot.resize((sw, sh), Image.LANCZOS)
    mask = Image.new('L', (sw, sh), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, sw - 1, sh - 1), radius=54, fill=255)
    x0, y0 = (W - sw) // 2, H - sh - 70
    shadow = Image.new('L', (W, H), 0)
    ImageDraw.Draw(shadow).rounded_rectangle((x0, y0 + 18, x0 + sw, y0 + sh + 18), radius=54, fill=150)
    img.paste((0, 0, 0), (0, 0), shadow.filter(ImageFilter.GaussianBlur(30)))
    img.paste(shot, (x0, y0), mask)
    ImageDraw.Draw(img).rounded_rectangle((x0 - 2, y0 - 2, x0 + sw + 1, y0 + sh + 1), radius=56, outline=(60, 66, 80), width=3)
    img.save(os.path.join(dst, f'{i + 1:02d}-{name.split("-", 1)[1]}.png'))
    print('wrote', name)
