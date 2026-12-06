"""Build offline British neural speech and matching IPA with Piper."""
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
import time
import numpy as np
from prepare import ROOT, read_tsv
from neural_voice import PiperEngine

RATE = 22050
MAX_SAMPLE = 262144
MAGIC = b'WDSVUK2\0'

def ascii_key(word):
    return bytes(c+32 if 65 <= c <= 90 else c for c in word.encode('utf-8')).decode('utf-8')

def clean_ipa(value):
    value = re.sub(r'\([a-z-]+\)', '', value)
    value = re.sub(r'\s+', ' ', value.replace('\u200d','').replace('\u200c','')).strip()
    value = unicodedata.normalize('NFC',value)
    if not value or any(unicodedata.category(c).startswith('C') for c in value):
        raise ValueError('Missing or invalid eSpeak IPA output')
    return '/' + value.strip('/') + '/'

def pcm16_from_wav(path):
    with wave.open(str(path),'rb') as wav:
        if wav.getsampwidth()!=2 or wav.getcomptype()!='NONE':
            raise ValueError('Expected uncompressed PCM16 WAV from Piper')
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
    pad=round(RATE*.035)
    data=data[max(0,audible[0]-pad):min(len(data),audible[-1]+pad+1)]
    data=np.concatenate((np.zeros(pad),data,np.zeros(pad)))
    pcm=np.clip(np.rint(data),-32768,32767).astype('<i2').tobytes()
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
    if media.get('format')!=2 or media.get('sample_width')!=2 or media['voice']!='en-gb' or media['rate']!=RATE:
        raise ValueError('Wrong voice/rate/sample format')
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

def cached_sample(directory,key,word):
    name=hashlib.sha256(key.encode('utf-8')).hexdigest()
    pcm_path=directory/(name+'.pcm');info_path=directory/(name+'.json')
    try:
        info=json.loads(info_path.read_text(encoding='utf-8'));pcm=pcm_path.read_bytes()
        if info['word']!=word or len(pcm)%4 or not 0<len(pcm)<=MAX_SAMPLE or hashlib.sha256(pcm).hexdigest()!=info['sha256']:
            return None
        return info['ipa'],pcm
    except (OSError,ValueError,KeyError):return None

def save_cached(directory,key,word,ipa,pcm):
    name=hashlib.sha256(key.encode('utf-8')).hexdigest()
    (directory/(name+'.pcm')).write_bytes(pcm)
    (directory/(name+'.json')).write_text(json.dumps({'word':word,'ipa':ipa,'sha256':hashlib.sha256(pcm).hexdigest()},ensure_ascii=False),encoding='utf-8')

def write_preview(samples):
    words=[w for w in ('congratulate','congratulation','congress','convention') if w in samples]
    with wave.open(str(ROOT/'wordds/speech-preview.wav'),'wb') as output:
        output.setnchannels(1);output.setsampwidth(2);output.setframerate(RATE)
        for word in words:
            output.writeframes(samples[word]);output.writeframes(bytes(round(RATE*.45)*2))
    (ROOT/'wordds/speech-preview-words.txt').write_text('Piper UK neural voice; 22050Hz PCM16\n'+' -> '.join(words)+'\n',encoding='utf-8')

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--font',type=Path,default=Path('/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf'))
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    words={}
    for level in (6,4):
        for word,_ in read_tsv(ROOT/f'wordds/cet{level}.tsv'):words.setdefault(ascii_key(word),word)
    pack=ROOT/'wordds/voice-uk.pak';metadata=ROOT/'wordds/media-uk.json'
    if args.check:
        validate_pack(pack,json.loads(metadata.read_text(encoding='utf-8')),words)
        print(f'Validated neural UK media: {len(words)} words, {pack.stat().st_size:,} bytes');return
    if not args.font.exists():raise SystemExit(f'Missing IPA font: {args.font}')
    engine=PiperEngine(ROOT);cache=ROOT/'.voice-cache'/engine.cache_key;cache.mkdir(parents=True,exist_ok=True)
    entries={};digest=hashlib.sha256();temporary_pack=pack.with_suffix('.building');samples={};hits=0;started=time.monotonic()
    with tempfile.TemporaryDirectory(prefix='wordds-neural-') as directory,temporary_pack.open('wb') as output:
        output.write(bytes(32));wav=Path(directory)/'word.wav'
        for number,key in enumerate(sorted(words),1):
            cached=cached_sample(cache,key,words[key])
            if cached is None:
                ipa=clean_ipa(engine.synthesize(words[key],wav));pcm=pcm16_from_wav(wav)
                save_cached(cache,key,words[key],ipa,pcm)
            else:ipa,pcm=cached;hits+=1
            entries[key]={'ipa':ipa,'offset':output.tell(),'size':len(pcm)}
            output.write(pcm);digest.update(key.encode('utf-8')+b'\0'+ipa.encode('utf-8')+b'\0'+pcm)
            if key in ('congratulate','congratulation','congress','convention'):samples[key]=pcm
            if number%100==0 or number==len(words):
                print(f'Neural UK speech: {number}/{len(words)}; cached={hits}; elapsed={time.monotonic()-started:.0f}s',flush=True)
        if output.tell()>480*1024*1024:raise ValueError('Speech pack exceeds NDS cartridge size budget')
        signature=digest.digest()[:16]
        output.seek(0);output.write(struct.pack('<8sII16s',MAGIC,RATE,len(entries),signature))
    media={'format':2,'voice':'en-gb','rate':RATE,'sample_width':2,'engine':engine.description,'synthetic':True,
           'speaker_model':'en_GB-cori-high','signature':signature.hex(),'entries':entries}
    validate_pack(temporary_pack,media,words)
    codes=patch_ipa_font(ROOT/'source/font_data.c',[item['ipa'] for item in entries.values()],args.font)
    temporary_pack.replace(pack)
    metadata.write_text(json.dumps(media,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    write_preview(samples);engine.copy_notices(ROOT/'licenses')
    copyright_path=Path('/usr/share/doc/fonts-noto-core/copyright')
    if copyright_path.exists():shutil.copyfile(copyright_path,ROOT/'licenses/fonts-noto-core-build-copyright.txt')
    (ROOT/'licenses/UK-MEDIA-NOTICE.txt').write_text(
        'WordDS offline neural UK media\nGenerated using Piper 1.3.0 and en_GB-cori-high; synthetic UK female speech.\n'
        'Piper and its model run only on the build host; the DS app contains PCM audio, not the engine/model.\n'
        'IPA is supplied by the model phonemizer; heteronyms use its default reading and are not individually verified.\n'
        'Voice source and pinned model metadata: Piper-voice-source.json and Piper-Cori-MODEL_CARD.txt.\n'
        'Piper engine: https://github.com/OHF-Voice/piper1-gpl (GPL-3.0-or-later).\n'
        'IPA bitmaps use Noto Sans (SIL Open Font License).\n',encoding='utf-8')
    print(f'Complete: {len(entries)} neural words, {pack.stat().st_size:,} PCM16 bytes; {len(codes)} IPA glyphs')

if __name__=='__main__':main()
