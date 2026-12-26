"""Build the LK Dark VLC skin and regenerate its window preview."""

import os
import zipfile
from copy import deepcopy
from io import BytesIO
from pathlib import Path

from lxml import etree as E
from PIL import Image, ImageDraw, ImageFont

s = Path(os.environ.get("VLC_HOME", "C:/Program Files/VideoLAN/VLC")) / "skins"

root = E.Element("Theme", version="2.0")


def add(parent, tag, **kw):
    return E.SubElement(parent, tag, **{k: str(v) for k, v in kw.items()})


add(root, "ThemeInfo", name="LK Dark", author="LK")
for role, size in [("titleFont", 20), ("clockFont", 22)]:
    add(root, "Font", id=role, file="FreeSans.ttf", size=size)
bg = "#131416"
white = "#fafafa"
images = {}


def save(name, im):
    images[name] = im

    add(root, "Bitmap", id=name, file=name + ".png", alphacolor="#ff00ff")


for n, w, h, c in [
    ("base", 960, 676, "#000000"),
    ("top", 960, 40, bg),
    ("bottom", 960, 96, bg),
    ("east", 6, 540, "#000000"),
    ("south", 960, 6, bg),
    ("eastBar", 6, 82, bg),
    ("corner", 12, 12, bg),
]:
    save(n, Image.new("RGB", (w, h), c))
for n in ["min", "max", "restore", "close", "pause", "play", "speaker", "mute"]:
    for hover in (0, 1):
        im = Image.new("RGB", (192, 192), bg)
        d = ImageDraw.Draw(im)

        def box(*p):
            return tuple(int(x * 4) for x in p)

        def line(*p, w=2, d=d):
            d.line(box(*p), white, int(w * 4), joint="curve")

        if hover:
            d.ellipse(
                box(1, 1, 47, 47) if n in ("play", "pause") else box(4, 4, 44, 44),
                "#303235",
            )
        if n == "min":
            line(18, 26, 30, 26, w=1.5)
        if n == "max":
            d.rectangle(box(18, 18, 30, 30), outline=white, width=6)
        if n == "restore":
            d.rectangle(box(17, 21, 27, 31), outline=white, width=6)
            line(21, 19, 21, 17, 31, 17, 31, 27, 29, 27, w=1.5)
        if n == "close":
            line(18, 18, 30, 30, w=1.5)
            line(30, 18, 18, 30, w=1.5)
        if n == "pause":
            for x in (13, 28):
                d.rounded_rectangle(box(x, 9, x + 7, 39), 6, white)
        if n == "play":
            d.polygon(box(14, 7, 41, 24, 14, 41), white)
        if n in ("speaker", "mute"):
            line(12, 20, 17, 20, 24, 14, 24, 34, 17, 28, 12, 28, 12, 19)
            if n == "speaker":
                for r in (7, 12):
                    d.arc(box(23 - r, 24 - r, 23 + r, 24 + r), -45, 45, white, 8)
            else:
                line(29, 21, 36, 28)
                line(29, 28, 36, 21)
        if n in ("min", "max", "restore", "close"):
            im = im.crop((16, 16, 176, 176))
        if n in ("play", "pause"):
            button = Image.new("RGB", (224, 192), bg)
            button.paste(im, (16, 0))
            im = button
        save(
            n + str(hover),
            im.resize((im.width // 4, im.height // 4), Image.Resampling.LANCZOS),
        )
save("thumb", Image.new("RGB", (4, 16), white))


# VLC selects one vertical frame according to the slider value.
def track(name, width, line, steps):
    im = Image.new("RGB", (width, 16 * (steps + 1)), bg)
    draw = ImageDraw.Draw(im)
    for i in range(steps + 1):
        y = i * 16 + 7
        draw.rectangle((0, y, width - 1, y + line - 1), "#45464a")
        filled = min(width, round(width * i / steps * (2 if name == "level" else 1)))
        if filled:
            draw.rectangle((0, y, filled - 1, y + line - 1), white)
    save(name, im)


track("progress", 960, 2, 480)
track("level", 96, 3, 192)
# Volume is normalized to 0..2. A sprite switches the glyph independently of
# VLC's mute flag, without muting the audio session at zero.
icons = Image.new("RGB", (21 * 48, 20 * 48), bg)
for i in range(420):
    icons.paste(images["speaker0" if i else "mute0"], (48 * (i % 21), 48 * (i // 21)))
save("soundStates", icons)
save("blank", Image.new("RGBA", (1, 1), (0, 0, 0, 0)))
save("soundHit", Image.new("RGBA", (48, 48), (255, 255, 255, 1)))
preview = Image.new("RGB", (960, 676))


def window(name, w, h, **kw):
    return add(
        add(root, "Window", id=name, position="Center", **kw),
        "Layout",
        id=name + "Layout",
        width=w,
        height=h,
        minwidth=min(w, 600),
        minheight=min(h, 320),
        maxwidth=16384 if name == "main" else w,
        maxheight=8640 if name == "main" else h,
    )


p = window("main", 960, 676)


def anchor(a):
    return {"lefttop": a, "rightbottom": a}


def pic(n, x, y, action="move", **kw):
    add(p, "Image", image=n, x=x, y=y, action=action, **kw)
    if p.getparent().get("id") == "main":
        preview.paste(images[n], (x, y))


def btn(n, x, y, act, a="lefttop", vis="true", show=True):
    add(
        p,
        "Button",
        up=n + "0",
        over=n + "1",
        x=x,
        y=y,
        action=act,
        visible=vis,
        **anchor(a),
    )
    if show:
        preview.paste(
            images[n + "0"],
            (x + 360 if p.tag == "Panel" else x, y + 612 if p.tag == "Panel" else y),
        )


def toggle(n, m, x, y, state, act, other, a="lefttop", on=False):
    btn(n, x, y, act, a, "not " + state, not on)
    btn(m, x, y, other, a, state, on)


pic("base", 0, 0, rightbottom="rightbottom", resize="scale")
add(
    p,
    "Video",
    x=0,
    y=40,
    width=954,
    height=540,
    rightbottom="rightbottom",
    visible="vlc.hasVout",
)
pic("top", 0, 0, action="move", rightbottom="righttop", resize="scale")
add(
    p,
    "Text",
    font="titleFont",
    text="$N",
    focus="false",
    x=20,
    y=8,
    width=800,
    color="#ffffff",
    rightbottom="righttop",
)
ImageDraw.Draw(preview).text(
    (20, 20),
    "Night Drive.mp4",
    white,
    ImageFont.truetype(str(s / "fonts/FreeSans.ttf"), 20),
    anchor="lm",
)
btn("min", 840, 0, "vlc.minimize()", "righttop")
btn("max", 880, 0, "vlc.fullscreen()", "righttop")
btn("close", 920, 0, "vlc.quit()", "righttop")
pic("bottom", 0, 580, lefttop="leftbottom", rightbottom="rightbottom", resize="scale")
stretch = {"lefttop": "leftbottom", "rightbottom": "rightbottom", "resize": "scale"}
seek = add(
    p,
    "Slider",
    id="seek",
    x=0,
    y=584,
    points="(0,8),(959,8)",
    value="time",
    up="thumb",
    lefttop="leftbottom",
    rightbottom="rightbottom",
)
add(seek, "SliderBackground", image="progress", nbvert=481)
preview.paste(images["progress"].crop((0, 164 * 16, 960, 165 * 16)), (0, 584))
preview.paste(images["thumb"], (327, 584))
add(
    p,
    "Text",
    font="clockFont",
    text="$t / $d",
    x=20,
    y=626,
    width=197,
    color="#ffffff",
    focus="false",
    **anchor("leftbottom"),
)
ImageDraw.Draw(preview).text(
    (20, 636),
    "24:12 / 47:36",
    white,
    ImageFont.truetype(str(s / "fonts/FreeSans.ttf"), 22),
    anchor="lm",
)
preview.paste(images["speaker0"], (790, 612))
volume = add(
    p,
    "Slider",
    x=842,
    y=628,
    points="(0,8),(192,8)",
    value="volume",
    up="thumb",
    **anchor("leftbottom"),
)
add(volume, "SliderBackground", image="level", nbvert=193)
preview.paste(images["level"].crop((0, 64 * 16, 96, 65 * 16)), (842, 628))
preview.paste(images["thumb"], (904, 628))
normal = "not main.isMaximized()"
pic(
    "east",
    954,
    40,
    "resizeE",
    lefttop="righttop",
    rightbottom="rightbottom",
    resize="scale",
    visible=normal,
)
pic("eastBar", 954, 594, "resizeE", visible=normal, **anchor("rightbottom"))
pic("south", 0, 670, "resizeS", visible=normal, **stretch)
pic("corner", 948, 664, "resizeSE", visible=normal, **anchor("rightbottom"))
p = add(
    p,
    "Panel",
    x=360,
    y=612,
    width=240,
    height=48,
    xkeepratio="true",
    **anchor("leftbottom"),
)
toggle("play", "pause", 92, 0, "vlc.isPlaying", "vlc.play()", "vlc.pause()", on=False)
# Convert the preview coordinates to screen-relative Skins2 panels.
layout = p.getparent()
# VLC resolves percentages on startup. Anchors preserve the resulting
# header and footer heights while the window is resized.
layout.set("width", "50%")
layout.set("height", "50%")
# VLC 3.0.24 skips saved window geometry for an empty layout ID.
# Keep this explicitly empty; omitting the attribute creates an ID.
layout.set("id", "")


def panel(pos, w, h, a, b=None, **opts):
    return add(
        layout,
        "Panel",
        position=pos,
        width=w,
        height=h,
        lefttop=a,
        rightbottom=b or a,
        **opts,
    )


items = list(layout)
edge = panel("NorthEast", 6, "100%", "righttop", "rightbottom")
caption = panel("NorthEast", 120, 40, "righttop")
bar = panel("South", "100%", "12%", "leftbottom", "rightbottom")
row = panel("South", "100%", 48, "leftbottom", "rightbottom", ymargin="5%", yoffset=24)
center = add(row, "Panel", position="Center", width=240, height=48, xkeepratio="true")
end = add(row, "Panel", position="East", width=170, height=48, **anchor("righttop"))
glyph = add(
    end,
    "Slider",
    points="(0,0),(1,0)",
    value="volume",
    up="blank",
    visible="not vlc.isMute",
)
add(glyph, "SliderBackground", image="soundStates", nbhoriz=21, nbvert=20)
add(end, "Button", up="soundHit", action="vlc.mute()", visible="not vlc.isMute")
add(end, "Button", up="mute0", over="mute1", action="vlc.mute()", visible="vlc.isMute")
for el in items:
    tag = el.tag
    name = el.get("image", "")

    def place(parent, x, y, a="lefttop", b=None, *, el=el, **opts):
        parent.append(el)
        el.attrib.update(
            {
                k: str(v)
                for k, v in dict(
                    x=x, y=y, lefttop=a, rightbottom=b or a, **opts
                ).items()
            }
        )

    if tag == "Video":
        el.attrib.update(
            {"width": "99%", "height": "83%", "y": "5%", "autoresize": "false"}
        )
    elif name == "base":
        el.attrib.update({"width": "100%", "height": "100%"})
    elif name == "top":
        el.attrib.update({"width": "100%", "height": "5%"})
    elif tag == "Text" and el.get("font") == "titleFont":
        el.set("width", "74%")
    elif tag == "Button" and el.get("y") == "0":
        place(caption, int(el.get("x")) - 840, 0)
    elif name == "bottom":
        place(bar, 0, 0, "lefttop", "righttop", width="100%", height="100%")
    elif tag == "Slider" and el.get("id") == "seek":
        place(bar, 0, 4, "lefttop", "righttop", width="100%")
    elif tag == "Text":
        place(row, 20, 10)
    elif tag == "Slider":
        place(end, 52, 16)
    elif tag == "Button":
        place(end, 0, 0)
    elif name == "east":
        place(edge, 0, 0, "lefttop", "leftbottom", height="100%")
    elif name == "eastBar":
        place(
            panel("SouthEast", 6, "12%", "rightbottom", yoffset=20), 0, 0, height="100%"
        )
    elif name == "south":
        place(
            panel("South", "100%", 6, "leftbottom", "rightbottom"),
            0,
            0,
            "lefttop",
            "righttop",
            width="100%",
        )
    elif name == "corner":
        place(panel("SouthEast", 12, 12, "rightbottom"), 0, 0)
    elif tag == "Panel":
        for button in list(el):
            center.append(button)
        layout.remove(el)
Path("docs").mkdir(exist_ok=True)
preview.save("docs/preview.png")
# A single shaped fullscreen controller with a transparent central area.
fs = add(root, "Window", id="fullscreenController", visible="false", position="North")
f = add(fs, "Layout", id="lkEdges", width="100%", height="120%")
add(f, "Image", image="top", width="100%", height=40, resize="scale")
f.append(deepcopy(layout.find("Text[@font='titleFont']")))
cap = add(f, "Panel", position="NorthEast", width=120, height=40)
for i, (icon, act) in enumerate(
    [
        ("min", "vlc.minimize()"),
        ("restore", "vlc.fullscreen()"),
        ("close", "vlc.quit()"),
    ]
):
    add(cap, "Button", x=i * 40, up=icon + "0", over=icon + "1", action=act)
fb = deepcopy(bar)
fb.set("height", "96")
fb.find("Image").set("action", "none")
fb.find("Slider").set("id", "fullSeek")
fr = deepcopy(row)
fr.set("ymargin", "16")
fr.set("yoffset", "0")
f.extend([fb, fr])
E.DTD(str(s / "skin.dtd")).assertValid(root)
xml = E.tostring(
    root,
    encoding="UTF-8",
    pretty_print=True,
    xml_declaration=True,
    doctype='<!DOCTYPE Theme PUBLIC "-//VideoLAN//DTD VLC Skins V2.0//EN" "skin.dtd">',
)
# Keep generated assets in memory and use stable timestamps.
archive = BytesIO()
with zipfile.ZipFile(archive, "w") as z:
    for name, bitmap in images.items():
        png = BytesIO()
        bitmap.save(png, format="PNG")
        z.writestr(
            zipfile.ZipInfo(name + ".png"),
            png.getvalue(),
            compress_type=zipfile.ZIP_DEFLATED,
        )
    z.writestr(zipfile.ZipInfo("theme.xml"), xml, compress_type=zipfile.ZIP_DEFLATED)
Path("LK-Dark.vlt").write_bytes(archive.getvalue())
