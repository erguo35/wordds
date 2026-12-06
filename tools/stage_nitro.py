"""Stage the already-validated speech pack for ndstool's NitroFS (-d)."""
from pathlib import Path
import shutil
import struct
ROOT=Path(__file__).resolve().parents[1]

def stage(pack: Path,destination: Path):
    with pack.open('rb') as source:
        header=source.read(32)
    if len(header)!=32:raise ValueError('Truncated speech header')
    magic,rate,count,_=struct.unpack('<8sII16s',header)
    if magic!=b'WDSVUK1\0' or rate!=11025 or not count or pack.stat().st_size<=32:
        raise ValueError('Invalid speech pack')
    destination.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(pack,destination)
    print(f'Staged embedded UK speech: {pack.stat().st_size:,} bytes')

if __name__=='__main__':stage(ROOT/'wordds/voice-uk.pak',ROOT/'nitro/voice-uk.pak')
