"""レース中の HUD の数字の画像（順位・ラップ・速度）を作り直すスクリプト。

画像の並び方（マスの数と大きさ）は前の画像と同じにしてある。描くコード（LapRankHud・SpeedMeterHud・
StandingsHud）は、マスの位置で切り取るので、画像を差し替えるだけで済む。

    python tools/make_hud_digits.py <太字の斜体フォント> [出力フォルダー]

フォントは Inter Display Black Italic（SIL Open Font License 1.1）で作った。
OFL は、フォントで描いた絵を画像としてゲームに入れることを認めている（フォントのファイル自体は同梱しない）。

作る画像
- ui2_rank.png         640x480。2x2 マスに「1ST」「2ND」「3RD」「4TH」。順位の色のグラデーションと黒い縁
- ui2_lap_digits.png   384x128。横に「1」「2」「3」「/」。白と黒い縁
- ui2_speed_digits.png 800x112。横に「1」〜「9」「0」。白と黒い縁（コードで色を掛けて、赤や順位の色にする）

白い文字は、コードで色を掛けると縁は黒いまま中だけ色が変わる。縁と影は掛けた色に関係なく黒く残る。
"""

import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

OUTLINE = (12, 14, 18, 255)  # 縁の色（ほぼ黒。HudColors::INK と同じくらい）
SHADOW_ALPHA = 150           # 右下に落とす影の濃さ

# 順位の色（上が明るく、下が濃い。HudColors::RANK と同じ色合い）
RANK_GRADIENTS = [
    ((255, 236, 150), (236, 160, 30)),   # 1位 金
    ((255, 255, 255), (160, 172, 188)),  # 2位 銀
    ((255, 205, 160), (186, 98, 44)),    # 3位 銅
    ((226, 230, 236), (118, 124, 136)),  # 4位 灰
]
RANK_SUFFIX = ["ST", "ND", "RD", "TH"]


def text_mask(font, text, squeeze):
    """文字の形（白黒）を、横を squeeze 倍に縮めて返す（太い字を少し細長くして、レースらしくする）。"""
    left, top, right, bottom = font.getbbox(text)
    pad = 4
    mask = Image.new("L", (right - left + pad * 2, bottom - top + pad * 2), 0)
    ImageDraw.Draw(mask).text((pad - left, pad - top), text, font=font, fill=255)
    width = max(1, round(mask.width * squeeze))
    return mask.resize((width, mask.height), Image.LANCZOS)


def grow(mask, radius):
    """形を radius px だけ太らせる（縁取りに使う）。"""
    return mask.filter(ImageFilter.MaxFilter(radius * 2 + 1)) if radius > 0 else mask


def gradient(size, top_rgb, bottom_rgb):
    """上から下へのグラデーション。"""
    w, h = size
    img = Image.new("RGBA", size)
    draw = ImageDraw.Draw(img)
    for y in range(h):
        t = y / max(1, h - 1)
        c = tuple(round(a + (b - a) * t) for a, b in zip(top_rgb, bottom_rgb))
        draw.line([(0, y), (w, y)], fill=c + (255,))
    return img


def styled(mask, fill_top, fill_bottom, outline, shadow):
    """影 → 縁 → 中身 の順に重ねた1文字分の絵を返す。"""
    m = outline + shadow + 2
    w, h = mask.width + m * 2, mask.height + m * 2
    base = Image.new("L", (w, h), 0)
    base.paste(mask, (m, m))

    edge = grow(base, outline)
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))

    if shadow > 0:
        sh = ImageChops.offset(edge, shadow, shadow).point(lambda p: p * SHADOW_ALPHA // 255)
        out.paste(Image.new("RGBA", (w, h), (0, 0, 0, 255)), (0, 0), sh)

    out.paste(Image.new("RGBA", (w, h), OUTLINE), (0, 0), edge)
    out.paste(gradient((w, h), fill_top, fill_bottom), (0, 0), base)
    return out


def fit(img, cell_w, cell_h, align="center"):
    """1マスの大きさに収める（はみ出す時だけ縮める）。"""
    scale = min(1.0, cell_w / img.width, cell_h / img.height)
    if scale < 1.0:
        img = img.resize((max(1, round(img.width * scale)), max(1, round(img.height * scale))), Image.LANCZOS)
    cell = Image.new("RGBA", (cell_w, cell_h), (0, 0, 0, 0))
    x = (cell_w - img.width) // 2 if align == "center" else cell_w - img.width
    cell.alpha_composite(img, (x, (cell_h - img.height) // 2))
    return cell


def digit_strip(font_path, chars, cell_w, cell_h, glyph_h, squeeze, outline, shadow):
    """白い数字を横に並べた画像を作る。"""
    # 数字の高さが glyph_h になる文字の大きさを探す
    size = glyph_h
    font = ImageFont.truetype(font_path, size)
    size = round(size * glyph_h / (font.getbbox("8")[3] - font.getbbox("8")[1]))
    font = ImageFont.truetype(font_path, size)

    strip = Image.new("RGBA", (cell_w * len(chars), cell_h), (0, 0, 0, 0))
    for i, ch in enumerate(chars):
        glyph = styled(text_mask(font, ch, squeeze), (255, 255, 255), (226, 232, 240), outline, shadow)
        strip.alpha_composite(fit(glyph, cell_w, cell_h), (i * cell_w, 0))
    return strip


def rank_sheet(font_path, cell_w=320, cell_h=240):
    """「1ST」〜「4TH」を 2x2 に並べた画像を作る。大きな数字の右上に小さな ST/ND/RD/TH を付ける。"""
    big = ImageFont.truetype(font_path, 260)
    small = ImageFont.truetype(font_path, 92)
    sheet = Image.new("RGBA", (cell_w * 2, cell_h * 2), (0, 0, 0, 0))
    for i in range(4):
        top_rgb, bottom_rgb = RANK_GRADIENTS[i]
        num = styled(text_mask(big, str(i + 1), 0.86), top_rgb, bottom_rgb, 9, 6)
        suf = styled(text_mask(small, RANK_SUFFIX[i], 0.9), top_rgb, bottom_rgb, 6, 4)

        # 数字の右上に添え字を少し重ねて置く（斜体なので、上ほど右へずらす）
        gap = -18
        art = Image.new("RGBA", (num.width + suf.width + gap, num.height), (0, 0, 0, 0))
        art.alpha_composite(num, (0, 0))
        art.alpha_composite(suf, (num.width + gap, 22))

        # マスの右寄せ（板が画面の右端に付くので、文字も右にそろえる）。縦はマスの真ん中
        cell = fit(art, cell_w - 16, cell_h - 8, align="right")
        sheet.alpha_composite(cell, ((i % 2) * cell_w + 8, (i // 2) * cell_h + 4))
    return sheet


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    font_path = sys.argv[1]
    out_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
        os.path.dirname(__file__), "..", "DirectX113D", "Asset", "Texture", "UI2")

    rank_sheet(font_path).save(os.path.join(out_dir, "ui2_rank.png"))
    digit_strip(font_path, "123/", 96, 128, 92, 0.82, 6, 4).save(os.path.join(out_dir, "ui2_lap_digits.png"))
    digit_strip(font_path, "1234567890", 80, 112, 82, 0.78, 5, 3).save(os.path.join(out_dir, "ui2_speed_digits.png"))
    print("書き出し先:", os.path.abspath(out_dir))


if __name__ == "__main__":
    main()
