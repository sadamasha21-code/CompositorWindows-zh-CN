"""Read real CLI exports with psd-tools 1.28.0 (test-only, installed via pip).

    python test-layered-psd.py path/to/Compositor.exe new-evidence-folder

Use an extracted test copy, since Compositor writes its portable Data directory.
These checks cover the PSD records and image data, not Photoshop's UI or layout engine.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import uuid

from PIL import Image, ImageChops, ImageDraw, ImageFont
from psd_tools import PSDImage
from psd_tools.constants import BlendMode, ColorMode, Resource, Tag


def uid():
    return str(uuid.uuid4()).upper()


def placement(x, y, width, height, rotation=0):
    return dict(origin=[x, y], size=[width, height], rotation=rotation,
                flipX=False, flipY=False, sampling="Nearest")


class Fixture:
    def __init__(self, path, width, height, dpi=72):
        self.path = path
        self.images = path / "images"
        self.images.mkdir(parents=True)
        self.layers = []
        self.manifest = dict(format="com.compositor.project", version=24,
                             documentID=uid(), colorSpace="sRGB", resolution=dpi,
                             width=width, height=height, layers=self.layers)

    def layer(self, name, x, y, size, color=None, rotation=0, **settings):
        layer = dict(name=name, id=uid(), isVisible=True, isGroup=color is None,
                     opacity=1, blendMode="Normal", transform=placement(x, y, *size, rotation))
        layer.update(settings)
        if color is not None:
            layer["imageFile"] = layer["id"] + ".png"
            image = color if isinstance(color, Image.Image) else Image.new("RGBA", size, color)
            image.save(self.images / layer["imageFile"])
        self.layers.append(layer)
        return layer["id"]

    def mask(self, linked, enabled, at=None):
        layer = self.layers[-1]
        layer.update(maskFile=layer["id"] + ".mask.png", maskEnabled=enabled, maskLinked=linked)
        if at is not None:
            layer["maskPlacement"] = at
        w, h = layer.get("maskPlacement", layer["transform"])["size"]
        mask = Image.new("L", (w, h), 0)
        mask.paste(128, (w // 3, 0, 2 * w // 3, h))
        mask.paste(255, (2 * w // 3, 0, w, h))
        mask.save(self.images / layer["maskFile"])

    def export(self, exe):
        self.manifest["activeLayerID"] = self.layers[-1]["id"]
        manifest = self.path / "manifest.json"
        manifest.write_text(json.dumps(self.manifest, ensure_ascii=False), encoding="utf-8")
        env = {k: v for k, v in os.environ.items() if not k.startswith(("QT_", "PYTHON"))}
        windows = os.environ["SystemRoot"]
        env["PATH"] = os.pathsep.join([os.path.join(windows, "System32"), windows])
        for ext in (".png", ".psd"):
            subprocess.run([exe, "--render-project", self.path, "--output", self.path.with_suffix(ext)],
                           cwd=self.path.parent, env=env, check=True, timeout=60)
        with self.path.with_suffix(".psd").open("rb") as f:
            assert f.read(6) == b"8BPS\x00\x01", "Output is not a PSD v1 file"
        psd = PSDImage.open(self.path.with_suffix(".psd"))
        assert psd.color_mode == ColorMode.RGB and psd.depth == 8
        assert psd.size == (self.manifest["width"], self.manifest["height"])
        dpi = psd.image_resources.get_data(Resource.RESOLUTION_INFO)
        assert dpi.horizontal == dpi.vertical == self.manifest["resolution"] * 65536
        cached = psd.topil(apply_icc=False).convert("RGBA")
        expected = Image.open(self.path.with_suffix(".png")).convert("RGBA")
        # PSD stores the preview matted against white. Compare premultiplied
        # channels after unmatting so tiny alpha values cannot amplify rounding.
        delta = ImageChops.difference(cached.convert("RGBa"), expected.convert("RGBa"))
        errors = [hi for lo, hi in delta.getextrema()]
        assert max(errors[:3]) <= 2 and errors[3] <= 1, ("PSD vs PNG maximum delta", errors)
        print("PASS PSD v1, RGB/8, DPI, preview vs PNG, channel errors", errors)
        return psd


def document(path):
    f = Fixture(path, 180, 100)
    background = Image.new("RGBA", (180, 100), (205, 228, 240, 255))
    background.paste((18, 82, 132, 111), (0, 0, 8, 8))
    background.paste((0, 0, 0, 0), (8, 0, 16, 8))
    f.layer("背景", 0, 0, background.size, background)
    f.layer("正片叠底", 10, 16, (60, 28), (220, 15, 18, 255), opacity=0.6, blendMode="Multiply")
    f.mask(linked=True, enabled=True)
    group = f.layer("图层组 / 设计", 0, 0, (180, 100))
    base = f.layer("底图", 92, 22, (56, 20), (1, 96, 172, 255), parentID=group)
    f.layer("剪贴", 111, 11, (35, 42), (67, 233, 190, 230), parentID=group, maskSourceID=base)
    f.layer("旋转", 40, 76, (20, 10), (76, 115, 12, 255), rotation=90)
    f.layer("隐藏图层", 14, 55, (20, 20), (240, 170, 76, 255), isVisible=False)
    f.mask(linked=False, enabled=False, at=placement(16, 57, 18, 12))
    # The project format stores a PNG appearance alongside editable text.
    text = dict(text="中文 PSD", fontFamily="Microsoft YaHei", fontSize=18,
                red=0, green=0, blue=0, alpha=1,
                colorRuns=[dict(location=3, length=3, red=1, green=0, blue=0)],
                fontRuns=[dict(location=3, length=3, fontFamily="Arial", fontSize=22,
                               fontStyle="Bold")])
    cache = Image.new("RGBA", (106, 36))
    painter = ImageDraw.Draw(cache)
    fonts = Path(os.environ["SystemRoot"]) / "Fonts"
    first, second = fonts / "msyh.ttc", fonts / "arialbd.ttf"
    painter.text((1, 2), "中文", fill="black",
                 font=ImageFont.truetype(str(first), 18) if first.exists() else ImageFont.load_default())
    painter.text((45, 3), "PSD", fill="red",
                 font=ImageFont.truetype(str(second), 22) if second.exists() else ImageFont.load_default())
    f.layer("标题（可编辑）", 65, 55, cache.size, cache, text=text)
    return f


def check_mask(layer, left, top, linked, enabled):
    assert layer.has_mask(), layer.name
    mask = layer.mask
    assert mask.disabled == (not enabled)
    # Photoshop uses bit 0 for an unlinked mask. Its bounds stay absolute.
    # https://mail.gnome.org/archives/commits-list/2017-September/msg02005.html
    assert bool(mask.flags.pos_relative_to_layer) == (not linked)
    raw = mask.topil()
    samples = [(x - mask.left, top - mask.top) for x in left]
    levels = [raw.getpixel(pt) for pt in samples]
    assert levels == [0, 128, 255], (layer.name, levels)


def check_layers(psd):
    assert [layer.name for layer in psd] == [
        "背景", "正片叠底", "图层组 / 设计", "旋转", "隐藏图层", "标题（可编辑）"
    ], [(layer.name, layer.kind) for layer in psd]
    bg, darken, group, rotated, hidden, title = psd
    assert bg.topil(apply_icc=False).getpixel((1, 1))[3] == 111
    assert darken.blend_mode == BlendMode.MULTIPLY and darken.opacity == 153
    assert darken.bbox == (10, 16, 70, 44)
    pixels = darken.topil(apply_icc=False)
    assert pixels.getpixel((2, 2)) == pixels.getpixel((55, 2)) == (220, 15, 18, 255)
    assert group.is_group() and [c.name for c in group] == ["底图", "剪贴"]
    assert not group[0].clipping and group[1].clipping
    assert not hidden.visible and darken.visible
    assert rotated.width < rotated.height
    assert rotated.topil().getpixel((50 - rotated.left, 81 - rotated.top))[3] == 255
    print("PASS layer order, Chinese names, opacity, Multiply, visibility, group, clipping, rotation")
    check_mask(darken, (12, 36, 65), 19, linked=True, enabled=True)
    check_mask(hidden, (17, 24, 32), 59, linked=False, enabled=False)
    print("PASS separate masks, polarity, gray values, link and disable flags, mask placement")
    assert title.kind == "type" and Tag.TYPE_TOOL_OBJECT_SETTING in title.tagged_blocks
    assert title.text == "中文 PSD", repr(title.text)
    assert title.engine_dict["Editor"]["Text"].value.rstrip("\r") == title.text
    runs = title.typesetting.runs
    assert "".join(run.text for run in runs).rstrip("\r") == title.text
    values = [(r.text, r.style.font_name, r.style.font_size, r.style.fill_color) for r in runs]
    assert len(runs) >= 2 and runs[0].style.font_name and runs[-1].style.font_name, values
    assert runs[0].style.font_name != runs[-1].style.font_name, values
    assert runs[0].style.font_size == 18 and runs[-1].style.font_size == 22, values
    assert runs[0].style.fill_color == (1, 0, 0, 0) and runs[-1].style.fill_color == (1, 1, 0, 0), values
    print("PASS native TySh, Unicode, EngineData, text runs", values)


def check_blends(exe, path):
    f = Fixture(path, 19, 13, dpi=300)
    modes = ["Normal", "Multiply", "Screen", "Overlay", "Darken", "Lighten", "Difference",
             "Color Dodge", "Color Burn", "Hue", "Saturation", "Color", "Luminosity",
             "Linear Burn", "Linear Dodge", "Soft Light", "Hard Light", "Vivid Light",
             "Linear Light", "Pin Light", "Hard Mix", "Exclusion", "Subtract", "Divide"]
    for index, name in enumerate(modes):
        f.layer(name, 0, 0, (19, 13), (index * 10, 165 - index, 153, 180), blendMode=name)
    psd = f.export(exe)
    assert [layer.name for layer in psd] == modes
    for layer in psd:
        assert layer.blend_mode == BlendMode[layer.name.replace(" ", "_").upper()], layer.name
    print("PASS all 24 blend mode keys")


def check_adjustments(exe, path):
    f = Fixture(path, 48, 32, dpi=144)
    f.manifest["guides"] = [
        dict(id=uid(), axis="vertical", position=4.5),
        dict(id=uid(), axis="horizontal", position=12),
    ]
    f.layer("底片", 0, 0, (48, 32), (80, 120, 170, 255))
    for kind in ("Exposure", "Levels", "Invert"):
        ranges = [dict(black=0, white=255, outputBlack=0, outputWhite=255, gamma=1) for _ in range(4)]
        adjustment = dict(kind=kind, hue=0, saturation=0, lightness=0, colorize=False,
                          levels=dict(channel="RGB", ranges=ranges),
                          curves=dict(channel="RGB", channels=[[dict(x=0, y=0), dict(x=255, y=255)]] * 4))
        if kind == "Exposure":
            adjustment["exposureSettings"] = dict(exposure=0.5, offset=-0.125, gamma=1.25)
        elif kind == "Levels":
            ranges[0].update(black=14, white=221, outputBlack=9, outputWhite=245, gamma=1.15)
            ranges[1].update(black=16)
        f.layer(kind, 0, 0, (48, 32), isGroup=False, adjustment=adjustment)
        if kind == "Invert":
            f.mask(linked=True, enabled=True)
    psd = f.export(exe)
    assert [layer.kind for layer in psd] == ["pixel", "exposure", "levels", "invert"]
    _, exposure, levels, invert = psd
    assert (exposure.exposure, exposure.exposure_offset, exposure.gamma) == (0.5, -0.125, 1.25)
    master = levels.data[0]
    assert (master.input_floor, master.input_ceiling, master.output_floor,
            master.output_ceiling, master.gamma) == (14, 221, 9, 245, 115)
    assert levels.data[1].input_floor == 16
    check_mask(invert, (3, 21, 42), 4, linked=True, enabled=True)
    guides = psd.image_resources.get_data(Resource.GRID_AND_GUIDES_INFO)
    assert sorted(guides.data) == [(144, 0), (384, 1)], guides.data
    print("PASS native Exposure, Levels, Invert with mask, vertical and horizontal guides")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    root = args.evidence.resolve()
    root.mkdir(parents=True)
    check_layers(document(root / "中文 分层.comp").export(exe))
    check_blends(exe, root / "混合模式.comp")
    check_adjustments(exe, root / "调整图层.comp")
