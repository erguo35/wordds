from pathlib import Path
import struct
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from check_embedded_media import verify
from stage_nitro import stage

class EmbeddedSpeechTests(unittest.TestCase):
    def fixture(self,root,name=b'voice-uk.pak'):
        pack=root/'voice.pak'
        payload=struct.pack('<8sII16s',b'WDSVUK1\0',11025,1,bytes(16))+b'\0\x7f\x80\0'
        pack.write_bytes(payload)
        fnt=struct.pack('<IHH',8,0,1)+bytes([len(name)])+name+b'\0'
        content=bytearray(0x200)+payload
        struct.pack_into('<4I',content,0x40,0x100,len(fnt),0x180,8)
        content[0x100:0x100+len(fnt)]=fnt
        struct.pack_into('<II',content,0x180,0x200,len(content))
        nds=root/'test.nds';nds.write_bytes(content)
        return nds,pack

    def test_embedded_speech_matches(self):
        with tempfile.TemporaryDirectory() as directory:
            nds,pack=self.fixture(Path(directory))
            self.assertEqual(verify(nds,pack),pack.stat().st_size)

    def test_embedded_speech_corruption(self):
        with tempfile.TemporaryDirectory() as directory:
            nds,pack=self.fixture(Path(directory));content=bytearray(nds.read_bytes());content[-1]^=1;nds.write_bytes(content)
            with self.assertRaisesRegex(ValueError,'checksum'):verify(nds,pack)

    def test_missing_root_voice_file(self):
        with tempfile.TemporaryDirectory() as directory:
            nds,pack=self.fixture(Path(directory),b'other.pak')
            with self.assertRaisesRegex(ValueError,'missing'):verify(nds,pack)

    def test_no_nitrofs(self):
        with tempfile.TemporaryDirectory() as directory:
            nds,pack=self.fixture(Path(directory));content=bytearray(nds.read_bytes());content[0x40:0x50]=bytes(16);nds.write_bytes(content)
            with self.assertRaisesRegex(ValueError,'no valid NitroFS'):verify(nds,pack)

    def test_truncated_payload(self):
        with tempfile.TemporaryDirectory() as directory:
            nds,pack=self.fixture(Path(directory));nds.write_bytes(nds.read_bytes()[:-1])
            with self.assertRaisesRegex(ValueError,'bounds'):verify(nds,pack)

    def test_out_of_bounds_file_id(self):
        with tempfile.TemporaryDirectory() as directory:
            nds,pack=self.fixture(Path(directory));content=bytearray(nds.read_bytes());struct.pack_into('<H',content,0x104,100);nds.write_bytes(content)
            with self.assertRaisesRegex(ValueError,'file ID'):verify(nds,pack)

    def test_stage_copies_exact_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);nds,pack=self.fixture(root);destination=root/'nitro/voice-uk.pak'
            stage(pack,destination);self.assertEqual(pack.read_bytes(),destination.read_bytes())

    def test_stage_rejects_bad_pack(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);pack=root/'bad.pak';pack.write_bytes(bytes(36))
            with self.assertRaises(ValueError):stage(pack,root/'nitro/voice-uk.pak')

if __name__=='__main__':unittest.main()
