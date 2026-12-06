"""Verify the finished NDS contains the exact speech pack in root NitroFS.

This reads the ROM's FNT/FAT and streams the embedded payload; no SDK needed.
"""
import hashlib
from pathlib import Path
import struct
import sys

def digest_region(source,start,length):
    source.seek(start);digest=hashlib.sha256()
    while length:
        chunk=source.read(min(length,1024*1024))
        if not chunk:raise ValueError('Truncated embedded payload')
        digest.update(chunk);length-=len(chunk)
    return digest.digest()

def verify(nds: Path,pack: Path):
    rom_size=nds.stat().st_size
    with nds.open('rb') as rom:
        header=rom.read(0x50)
        if len(header)<0x50:raise ValueError('Truncated NDS header')
        fnt,fnt_size,fat,fat_size=struct.unpack_from('<4I',header,0x40)
        if not fnt or fnt_size<9 or not fat or fat_size<8 or fat_size%8:
            raise ValueError('NDS has no valid NitroFS tables')
        if fnt+fnt_size>rom_size or fat+fat_size>rom_size or fnt_size>1024*1024:
            raise ValueError('NitroFS table outside ROM')
        rom.seek(fnt);names=rom.read(fnt_size)
        position,file_id,_=struct.unpack_from('<IHH',names)
        if not 8<=position<len(names):raise ValueError('Invalid NitroFS root directory')
        target=None
        while position<len(names):
            length=names[position];position+=1
            if length==0:break
            is_directory=bool(length&0x80);length&=0x7f
            if position+length+(2 if is_directory else 0)>len(names):raise ValueError('Truncated NitroFS filename')
            name=names[position:position+length];position+=length
            if is_directory:position+=2
            else:
                if name==b'voice-uk.pak':target=file_id
                file_id+=1
        if target is None:raise ValueError('voice-uk.pak missing from NDS NitroFS root')
        if (target+1)*8>fat_size:raise ValueError('Speech file ID outside NitroFS FAT')
        rom.seek(fat+target*8);start,end=struct.unpack('<II',rom.read(8))
        if start<0x50 or end<start or end>rom_size or end-start!=pack.stat().st_size:
            raise ValueError('Embedded speech size/bounds mismatch')
        embedded=digest_region(rom,start,end-start)
    with pack.open('rb') as source:expected=digest_region(source,0,pack.stat().st_size)
    if embedded!=expected:raise ValueError('Embedded speech checksum mismatch')
    return end-start

if __name__=='__main__':
    if len(sys.argv)!=3:raise SystemExit('Usage: check_embedded_media.py wordds.nds nitro/voice-uk.pak')
    size=verify(Path(sys.argv[1]),Path(sys.argv[2]));print(f'Verified speech INSIDE .nds: {size:,} bytes')
