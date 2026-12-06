"""Validate and embed both complete decks; no runtime disk access for vocabulary."""
from __future__ import annotations
import argparse
import json
import re
from pathlib import Path
from definitions import unescape_tsv
ROOT = Path(__file__).resolve().parents[1]
MAX_WORDS = 12000
def fnv(text: str) -> int:
    value = 2166136261
    for byte in text.encode('utf-8'): value = ((value ^ byte)*16777619)&0xffffffff
    return value
def read_tsv(path: Path) -> list[tuple[str,str]]:
    if path.stat().st_size > 1024*1024: raise ValueError('单套词库超过1 MiB')
    entries,seen=[],set()
    for number,line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(),1):
        if not line or line.startswith('#'): continue
        if '\t' not in line: raise ValueError(f'第{number}行缺少制表符')
        word,meaning=line.split('\t',1)
        meaning=unescape_tsv(meaning)
        if not word or any(ord(c)<32 or ord(c)>0x2ff for c in word):
            raise ValueError(f'第{number}行词条含不支持的字符')
        if len(word.encode('utf-8'))>63 or not meaning or len(meaning.encode('utf-8'))>2047:
            raise ValueError(f'第{number}行词条/释义超限或为空')
        if any(ord(c)<32 and c!='\n' for c in meaning): raise ValueError(f'第{number}行释义含控制字符')
        key=fnv(word)
        if key in seen: raise ValueError(f'重复词条或哈希冲突：{word}')
        seen.add(key); entries.append((word,meaning))
    if not 1<=len(entries)<=MAX_WORDS: raise ValueError('词库必须包含1至12000条')
    return entries
def c_string(value: str) -> str:
    # JSON's \u0000 is not a C string escape. Use an explicit octal NUL.
    return json.dumps(value,ensure_ascii=False).replace('\\u0000','\\000')
def write_builtin(decks: dict[int,list[tuple[str,str]]], output: Path, complete: bool) -> None:
    packed_bytes=sum(len((word+'\0'+meaning+'\0').encode('utf-8')) for entries in decks.values() for word,meaning in entries)
    if packed_bytes>1_500_000: raise ValueError('内置词库超过NDS内存预算1,500,000字节')
    # Index words across both decks without duplicating their strings in RAM.
    locations={}
    for level in (6,4):
        offset=0
        for word,meaning in decks[level]:
            key=bytes(c+32 if 65<=c<=90 else c for c in word.encode('utf-8'))
            locations.setdefault(key,(level,offset,offset+len(word.encode('utf-8'))+1))
            offset+=len((word+'\0'+meaning+'\0').encode('utf-8'))
    media_path=ROOT/'wordds/media-uk.json'
    media=json.loads(media_path.read_text(encoding='utf-8')) if media_path.exists() else {}
    voices=media.get('entries',{})
    ready=bool(voices) and set(voices)=={key.decode('utf-8') for key in locations}
    if ready:
        from build_media import validate_pack
        validate_pack(ROOT/'wordds/voice-uk.pak',media,{key.decode('utf-8') for key in locations})
    with output.open('w',encoding='utf-8',newline='\n') as out:
        out.write('/* WORDDS_FULL_BUILD */\n' if complete else '/* WORDDS_TEST_FIXTURES_ONLY */\n')
        if ready: out.write('/* WORDDS_MEDIA_READY */\n')
        out.write('#include "model.h"\n')
        for level in (4,6):
            out.write(f'static const char cet{level}_data[] =\n')
            for word,meaning in decks[level]: out.write(c_string(word+'\0'+meaning+'\0')+'\n')
            out.write(';\n')
        out.write('const BuiltinDeck builtin_decks[2] = {\n')
        for level in (4,6):
            out.write('{cet%d_data,sizeof(cet%d_data)-1,%d,%d,%s},\n'%(level,level,len(decks[level]),level,'true' if complete else 'false'))
        out.write('};\n')
        out.write('const DictEntry builtin_dictionary[] = {\n')
        for key in sorted(locations):
            level,word_offset,meaning_offset=locations[key]
            item=voices.get(key.decode('utf-8'),{}) if ready else {}
            out.write('{cet%d_data+%d,cet%d_data+%d,%s,%d,%d},\n'%(level,word_offset,level,meaning_offset,
                c_string(item.get('ipa','')),item.get('offset',0),item.get('size',0)))
        out.write('};\nconst unsigned builtin_dictionary_count = sizeof(builtin_dictionary)/sizeof(builtin_dictionary[0]);\n')
        signature=bytes.fromhex(media['signature']) if ready else bytes(16)
        out.write('const unsigned char voice_pack_signature[16] = {%s};\n'%','.join(map(str,signature)))
        out.write('const unsigned voice_pack_count = %d;\n'%(len(voices) if ready else 0))
def patch_ascii_font(path: Path) -> None:
    from PIL import Image,ImageDraw,ImageFont
    import math
    font=ImageFont.load_default(size=14) # Aileron Regular, CC0
    rows={}
    for code in range(32,127):
        ch=chr(code); image=Image.new('L',(16,16))
        # Same scale and SAME baseline for every glyph. No per-glyph resizing.
        ImageDraw.Draw(image).text((0,12),ch,font=font,anchor='ls',fill=255)
        width=min(16,max(2,math.ceil(font.getlength(ch))+1))
        values=[sum(1<<(7-x) for x in range(8) if image.getpixel((start+x,y))>=100)
                for y in range(16) for start in (0,8)]
        rows[code]='{%d,%d,{%s}},'%(code,width,','.join(map(str,values)))
    source=path.read_text(encoding='utf-8')
    def replace(match): return rows.get(int(match[1]),match[0])
    source=re.sub(r'^\{(\d+),\d+,\{[\d,]+\}\},',replace,source,flags=re.M)
    path.write_text(source,encoding='utf-8',newline='\n')
def main() -> None:
    parser=argparse.ArgumentParser()
    parser.add_argument('--fix-ascii',action='store_true')
    parser.add_argument('--require-full',action='store_true')
    parser.add_argument('--require-media',action='store_true')
    args=parser.parse_args()
    paths={n:ROOT/f'wordds/cet{n}.tsv' for n in (4,6)}
    paths={n:path if path.exists() else ROOT/'wordds/words.tsv' for n,path in paths.items()}
    decks={n:read_tsv(path) for n,path in paths.items()}
    complete=all('# WORDDS_FULL_V22' in path.read_text(encoding='utf-8').splitlines()[0] for path in paths.values())
    if args.require_full and (not complete or len(decks[4])<3500 or len(decks[6])<4500):
        raise ValueError('完整词库尚未导入；拒绝发布示例版')
    write_builtin(decks,ROOT/'source/demo_data.c',complete)
    if args.require_media and 'WORDDS_MEDIA_READY' not in (ROOT/'source/demo_data.c').read_text(encoding='utf-8'):
        raise ValueError('UK音标/语音未生成完整，请先运行tools/build_media.py')
    if args.fix_ascii: patch_ascii_font(ROOT/'source/font_data.c')
    print(f'Embedded CET4={len(decks[4])}, CET6={len(decks[6])}; complete={complete}')
if __name__=='__main__': main()
