"""Build offline British speech and matching IPA with eSpeak NG (build host only)."""
from __future__ import annotations
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unicodedata
import wave
import numpy as np
from prepare import ROOT, read_tsv

RATE = 11025
MAX_SAMPLE = 131072
MAGIC = b'WDSVUK1\0'

def ascii_key(word):
    return bytes(c+32 if 65 <= c <= 90 else c for c in word.encode('utf-8')).decode('utf-8')

def clean_ipa(value):
    value = re.sub(r'\([a-z-]+\)', '', value)
    value = re.sub(r'\s+', ' ', value.replace('\u200d','').replace('\u200c','')).strip()
    value = unicodedata.normalize('NFC',value)
    if not value or any(unicodedata.category(c).startswith('C') for c in value):
        raise ValueError('Missing or invalid eSpeak IPA output')
    return '/' + value.strip('/') + '/'

def pcm8_from_wav(path):
    with wave.open(str(path),'rb') as wav:
        if wav.getsampwidth()!=2 or wav.getcomptype()!='NONE':
            raise ValueError('Expected uncompressed PCM16 WAV from eSpeak NG')
        channels, rate = wav.getnchannels(), wav.getframerate()
        data=np.frombuffer(wav.readframes(wav.getnframes()),dtype='<i2').astype(np.float64)
    if not len(data) or channels<1 or rate<8000: raise ValueError('Empty/invalid WAV')
    data=data.reshape(-1,channels).mean(axis=1)
    if rate==RATE*2: data=data[:len(data)//2*2].reshape(-1,2).mean(axis=1)
    elif rate!=RATE:
        size=round(len(data)*RATE/rate)
        data=np.interp(np.arange(size)*rate/RATE,np.arange(len(data)),data)
    audible=np.flatnonzero(np.abs(data)>96)
    if not len(audible): raise ValueError('Silent speech sample')
    pad=round(RATE*.025)
    data=data[max(0,audible[0]-pad):min(len(data),audible[-1]+pad+1)]
    data=np.concatenate((np.zeros(pad),data,np.zeros(pad)))
    pcm=np.clip(np.rint(data/256),-128,127).astype('i1').tobytes()
    pcm+=b'\0'*((-len(pcm))%4)
    if len(pcm)>MAX_SAMPLE: raise ValueError('Speech sample exceeds DS buffer; refusing to truncate')
    return pcm

def patch_ipa_font(path, ipas, font_path):
    from PIL import Image, ImageDraw, ImageFont, ImageChops
    font=ImageFont.truetype(str(font_path),14)
    codes=sorted({ord(c) for ipa in ipas for c in ipa if ord(c)>=127})
    missing=bytes(font.getmask(chr(0x10ffff)))
    rows={}
    for code in codes:
        ch=chr(code)
        if bytes(font.getmask(ch))==missing: raise ValueError(f'IPA font missing U+{code:04X}')
        image=Image.new('L',(16,16))
        if unicodedata.combining(ch):
            ImageDraw.Draw(image).text((4,12),'a'+ch,font=font,anchor='ls',fill=255)
            base=Image.new('L',(16,16));ImageDraw.Draw(base).text((4,12),'a',font=font,anchor='ls',fill=255)
            image=ImageChops.subtract(image,base);width=16
        else:
            ImageDraw.Draw(image).text((0,12),ch,font=font,anchor='ls',fill=255)
            width=min(16,max(2,math.ceil(font.getlength(ch))+1))
        bits=[sum(1<<(7-x) for x in range(8) if image.getpixel((start+x,y))>=80)
              for y in range(16) for start in (0,8)]
        if not any(bits): raise ValueError(f'Empty IPA bitmap U+{code:04X}')
        rows[code]='{%d,%d,{%s}},'%(code,width,','.join(map(str,bits)))
    source=path.read_text(encoding='utf-8')
    entries={int(m[1]):m[0] for m in re.finditer(r'^\{(\d+),\d+,\{[\d,]+\}\},',source,re.M)}
    entries.update(rows)
    start=source.index('\n',source.index('font_glyphs[]'))+1
    end=source.index('};',start)
    source=source[:start]+'\n'.join(entries[c] for c in sorted(entries))+'\n'+source[end:]
    path.write_text(source,encoding='utf-8',newline='\n')
    return codes

def validate_pack(pack, media, expected_words=None):
    entries=media['entries'];size=pack.stat().st_size
    if media['voice']!='en-gb' or media['rate']!=RATE: raise ValueError('Wrong voice/rate')
    if expected_words is not None and set(entries)!=set(expected_words): raise ValueError('Incomplete media vocabulary')
    signature=bytes.fromhex(media['signature'])
    if len(signature)!=16: raise ValueError('Invalid media signature')
    expected=32;digest=hashlib.sha256()
    with pack.open('rb') as source:
        if source.read(32)!=struct.pack('<8sII16s',MAGIC,RATE,len(entries),signature):
            raise ValueError('Pack header does not match embedded metadata')
        for word,item in sorted(entries.items(),key=lambda pair:pair[1]['offset']):
            offset,length=item['offset'],item['size']
            if offset!=expected or offset%4 or length%4 or not 0<length<=MAX_SAMPLE or offset+length>size:
                raise ValueError(f'Invalid media offset/size: {word}')
            if not item['ipa'].startswith('/') or not item['ipa'].endswith('/'): raise ValueError('Invalid IPA')
            sample=source.read(length)
            if len(sample)!=length: raise ValueError('Truncated media sample')
            digest.update(word.encode('utf-8')+b'\0'+item['ipa'].encode('utf-8')+b'\0'+sample)
            expected+=length
    if expected!=size or digest.digest()[:16]!=signature: raise ValueError('Pack checksum mismatch')

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--espeak',default='espeak-ng')
    parser.add_argument('--font',type=Path,default=Path('/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf'))
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    words={}
    for level in (6,4):
        for word,_ in read_tsv(ROOT/f'wordds/cet{level}.tsv'): words.setdefault(ascii_key(word),word)
    pack=ROOT/'wordds/voice-uk.pak';metadata=ROOT/'wordds/media-uk.json'
    if args.check:
        validate_pack(pack,json.loads(metadata.read_text(encoding='utf-8')),words)
        print(f'Validated UK media: {len(words)} words, {pack.stat().st_size:,} bytes');return
    if not shutil.which(args.espeak): raise SystemExit('Install espeak-ng, python3-numpy, python3-pil, fonts-noto-core first')
    if not args.font.exists(): raise SystemExit(f'Missing IPA font: {args.font}')
    entries={};digest=hashlib.sha256();temporary_pack=pack.with_suffix('.building')
    version=subprocess.run([args.espeak,'--version'],check=True,capture_output=True,text=True).stdout.strip()
    with tempfile.TemporaryDirectory(prefix='wordds-uk-') as directory, temporary_pack.open('wb') as output:
        output.write(bytes(32));wav=Path(directory)/'word.wav'
        for number,key in enumerate(sorted(words),1):
            # Lowercase only the dictionary key; preserve source capitalization for acronyms.
            result=subprocess.run([args.espeak,'-v','en-gb','-s','145','-z','--ipa','-w',str(wav),'--',words[key]],
                                  check=True,capture_output=True,encoding='utf-8',timeout=20)
            ipa=clean_ipa(result.stdout);pcm=pcm8_from_wav(wav)
            entries[key]={'ipa':ipa,'offset':output.tell(),'size':len(pcm)}
            output.write(pcm);digest.update(key.encode('utf-8')+b'\0'+ipa.encode('utf-8')+b'\0'+pcm)
            if number%250==0 or number==len(words): print(f'UK speech: {number}/{len(words)}',flush=True)
        signature=digest.digest()[:16]
        output.seek(0);output.write(struct.pack('<8sII16s',MAGIC,RATE,len(entries),signature))
    media={'format':1,'voice':'en-gb','rate':RATE,'engine':version,'synthetic':True,
           'signature':signature.hex(),'entries':entries}
    validate_pack(temporary_pack,media,words)
    codes=patch_ipa_font(ROOT/'source/font_data.c',[item['ipa'] for item in entries.values()],args.font)
    temporary_pack.replace(pack)
    metadata.write_text(json.dumps(media,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    for package in ('espeak-ng','fonts-noto-core'):
        copyright_path=Path('/usr/share/doc')/package/'copyright'
        if copyright_path.exists(): shutil.copyfile(copyright_path,ROOT/f'licenses/{package}-build-copyright.txt')
    (ROOT/'licenses/UK-MEDIA-NOTICE.txt').write_text(
        'WordDS offline UK media\nGenerated with eSpeak NG en-gb; synthetic speech, not human recordings.\n'
        'IPA describes the generated speech, and has not been individually dictionary-verified.\n'
        'Heteronyms use the synthesizer default reading. eSpeak NG is a build dependency only;\n'
        'its engine and voice database are not linked or copied into WordDS.\n'
        'IPA bitmaps use Noto Sans (SIL Open Font License); see fonts-noto-core-build-copyright.txt.\n',encoding='utf-8')
    print(f'Complete: {len(entries)} words, {pack.stat().st_size:,} audio bytes; {len(codes)} IPA glyphs')

if __name__=='__main__': main()
