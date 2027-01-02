"""Draw the registration plates used by the bundled vehicle models."""
from PIL import Image, ImageDraw, ImageFont

LETTERS = 'АВЕКМНОРСТУХ'
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'


def plate_number(index, police=False):
    if police:
        return LETTERS[index % 12] + ' ' + str(1000 + (index * 137) % 9000).zfill(4)
    return (LETTERS[index % 12] + ' ' + str(120 + (index * 137) % 870).zfill(3) + ' ' +
            LETTERS[(index * 3 + 4) % 12] + LETTERS[(index * 5 + 7) % 12])


def plate_image(text, region, police=False):
    background = (22, 72, 152) if police else (235, 237, 230)
    ink = (245, 246, 245) if police else (20, 22, 22)
    img = Image.new('RGB', (1024, 224), background)
    draw = ImageDraw.Draw(img)
    size = 145
    while True:
        font = ImageFont.truetype(FONT, size)
        if font.getlength(text) <= 730 or size <= 90:
            break
        size -= 2
    small = ImageFont.truetype(FONT, 72)
    tiny = ImageFont.truetype(FONT, 29)
    draw.rounded_rectangle((5, 5, 1018, 218), radius=13, outline=ink, width=7)
    draw.line((795, 12, 795, 210), fill=ink, width=5)
    draw.text((25, 108), text, font=font, fill=ink, anchor='lm')
    draw.text((905, 71), region, font=small, fill=ink, anchor='mm')
    draw.text((851, 159), 'RUS', font=tiny, fill=ink, anchor='mm')
    for j, color in enumerate(((245, 245, 245), (25, 65, 166), (190, 34, 40))):
        draw.rectangle((916, 139 + j * 13, 990, 151 + j * 13), fill=color)
    return img
