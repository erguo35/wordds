"""Validate TSV, build fallback C data and optional OFL font bitmaps."""
from __future__ import annotations
import argparse
import json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]

def fnv(text: str) -> int:
    value = 2166136261
    for byte in text.encode('ascii'):
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value

def read_tsv(path: Path) -> list[tuple[str, str]]:
    if path.stat().st_size > 1024 * 1024:
        raise ValueError('词库超过1 MiB')
    entries, seen = [], set()
    for number, line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
        if not line or line.startswith('#'):
            continue
        if '\t' not in line:
            raise ValueError(f'第{number}行缺少制表符')
        word, meaning = line.split('\t', 1)
        if not word or not word.isascii() or any(ord(c) < 32 or ord(c) > 126 for c in word):
            raise ValueError(f'第{number}行英文词条无效')
        if len(word) > 63 or not meaning or len(meaning.encode('utf-8')) > 2047:
            raise ValueError(f'第{number}行长度超限或缺少释义')
        if '\t' in meaning or '\x00' in meaning or '\x00' in word:
            raise ValueError(f'第{number}行含非法控制字符')
        key = fnv(word)
        if key in seen:
            raise ValueError(f'第{number}行词条重复或键冲突：{word}')
        seen.add(key)
        entries.append((word, meaning))
    if not 1 <= len(entries) <= 8000:
        raise ValueError('词库必须包含1至8000条')
    return entries

def write_demo(entries: list[tuple[str, str]], output: Path) -> None:
    # Keep fallback small, even if full deck has been imported.
    lines = ['#include "model.h"', 'const char demo_deck[] =']
    for word, meaning in entries[:120]:
        lines.append(json.dumps(word + '\t' + meaning + '\n', ensure_ascii=False))
    output.write_text('\n'.join(lines) + ';\n', encoding='utf-8')

def write_font(path: Path, output: Path) -> None:
    from PIL import Image, ImageDraw, ImageFont
    font = ImageFont.truetype(str(path), 16)
    try:
        axes = font.get_variation_axes()
        font.set_variation_by_axes([500 if axis['name'] == b'Weight' else axis['default'] for axis in axes])
    except OSError:
        pass
    # Bitmap subset includes all basic CJK, western punctuation and IPA.
    codes = sorted(set(range(32, 0x300)) | set(range(0x2000, 0x2070)) |
                   set(range(0x3000, 0x3040)) | set(range(0x4e00, 0xa000)) |
                   set(range(0xff00, 0xfff0)))
    with output.open('w', encoding='utf-8', newline='\n') as out:
        out.write('/* Noto Sans SC raster subset; SIL OFL 1.1; see licenses/. */\n#include "model.h"\n')
        out.write('const Glyph font_glyphs[] = {\n')
        for code in codes:
            width = 8 if code < 0x300 or 0xff61 <= code <= 0xffdc else 16
            ch = chr(code)
            canvas = Image.new('L', (32, 24))
            draw = ImageDraw.Draw(canvas)
            bbox = draw.textbbox((0, 0), ch, font=font)
            if ch != ' ':
                draw.text((-bbox[0], -bbox[1]), ch, font=font, fill=255)
                part = canvas.crop((0, 0, max(1, bbox[2]-bbox[0]), max(1, bbox[3]-bbox[1])))
                if part.width > width or part.height > 15:
                    ratio = min(width / part.width, 15 / part.height)
                    part = part.resize((max(1, int(part.width * ratio)), max(1, int(part.height * ratio))))
                image = Image.new('L', (16, 16))
                image.paste(part, ((width - part.width) // 2, 15 - part.height))
            else:
                image = Image.new('L', (16, 16))
            data = []
            for y in range(16):
                for x0 in (0, 8):
                    data.append(sum((1 << (7-x)) for x in range(8) if image.getpixel((x0+x, y)) >= 100))
            out.write('{%d,%d,{%s}},\n' % (code, width, ','.join(map(str, data))))
        out.write('};\nconst unsigned font_count = sizeof(font_glyphs) / sizeof(font_glyphs[0]);\n')
    print(f'Font: {len(codes)} glyphs; {len(codes)*36:,} bytes before linker alignment')

def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--font', type=Path, help='OFL NotoSansSC TTF; only needed to regenerate font_data.c')
    parser.add_argument('--deck', type=Path, default=ROOT/'wordds/words.tsv')
    args = parser.parse_args()
    entries = read_tsv(args.deck)
    write_demo(entries, ROOT/'source/demo_data.c')
    if args.font:
        write_font(args.font, ROOT/'source/font_data.c')
    print(f'Validated {len(entries)} entries; fallback embeds {min(120, len(entries))}')

if __name__ == '__main__':
    main()
