import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import wave
from types import SimpleNamespace
from unittest.mock import patch
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_media import RATE,MAGIC,ascii_key,clean_ipa,pcm16_from_wav,validate_pack,patch_ipa_font
from prepare import ROOT,read_tsv
import build_media
import prepare

class MediaTests(unittest.TestCase):
    def test_high_frequency_speech_detail_is_retained(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'tone.wav'
            signal=np.rint(12000*np.sin(2*np.pi*6000*np.arange(RATE//4)/RATE)).astype('<i2')
            with wave.open(str(path),'wb') as wav:
                wav.setnchannels(1);wav.setsampwidth(2);wav.setframerate(RATE);wav.writeframes(signal.tobytes())
            result=np.frombuffer(pcm16_from_wav(path),dtype='<i2')
            spectrum=np.abs(np.fft.rfft(result));frequency=np.fft.rfftfreq(len(result),1/RATE)[spectrum.argmax()]
            self.assertAlmostEqual(frequency,6000,delta=10)
            self.assertGreater(result.max(),10000)

    def test_cached_audio_corruption_forces_regeneration(self):
        with tempfile.TemporaryDirectory() as directory:
            cache=Path(directory);pcm=b'\0\x20\0\xe0'
            build_media.save_cached(cache,'test','Test','/test/',pcm)
            self.assertEqual(build_media.cached_sample(cache,'test','Test'),('/test/',pcm))
            self.assertIsNone(build_media.cached_sample(cache,'test','TEST'))
            next(cache.glob('*.pcm')).write_bytes(bytes(4))
            self.assertIsNone(build_media.cached_sample(cache,'test','Test'))

    def test_old_low_quality_pack_format_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'old.pak';path.write_bytes(bytes(36))
            media={'format':1,'sample_width':1,'voice':'en-gb','rate':11025,'entries':{}}
            with self.assertRaisesRegex(ValueError,'sample format'):validate_pack(path,media)
    def test_ipa_clean_and_missing(self):
        self.assertEqual(clean_ipa(' (en)  kəŋɡɹˈatʃʊlˌeɪʃən\n'),'/kəŋɡɹˈatʃʊlˌeɪʃən/')
        with self.assertRaises(ValueError): clean_ipa('  ')
        self.assertEqual(ascii_key('Congress'),'congress')

    def test_signed_pcm16_resample_and_alignment(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'test.wav'
            # Alternating positive/negative runs retain both signs after 2:1 resampling.
            data=np.tile(np.array([32767]*10+[-32768]*10,dtype='<i2'),100)
            with wave.open(str(path),'wb') as wav:
                wav.setnchannels(1);wav.setsampwidth(2);wav.setframerate(RATE*2);wav.writeframes(data.tobytes())
            sample=pcm16_from_wav(path);values=np.frombuffer(sample,dtype='<i2')
            self.assertEqual(len(sample)%4,0)
            self.assertEqual(values.max(),32767);self.assertEqual(values.min(),-32768)
            self.assertLessEqual(abs(len(values)-(len(data)//2+2*round(RATE*.035))),1)
            self.assertTrue(np.all(values[:200]==0))

    def test_silence_is_not_published(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'test.wav'
            with wave.open(str(path),'wb') as wav:
                wav.setnchannels(1);wav.setsampwidth(2);wav.setframerate(RATE);wav.writeframes(bytes(1000))
            with self.assertRaisesRegex(ValueError,'Silent'): pcm16_from_wav(path)

    def test_pack_signature_bounds_and_truncation(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'voice.pak';sample=b'\0\x7f\x80\0';ipa='/test/'
            digest=hashlib.sha256(b'test\0'+ipa.encode()+b'\0'+sample).digest()[:16]
            media={'format':2,'sample_width':2,'voice':'en-gb','rate':RATE,'signature':digest.hex(),
                   'entries':{'test':{'ipa':ipa,'offset':32,'size':4}}}
            content=struct.pack('<8sII16s',MAGIC,RATE,1,digest)+sample
            path.write_bytes(content);validate_pack(path,media,{'test'})
            path.write_bytes(content[:-1])
            with self.assertRaises(ValueError):validate_pack(path,media)
            path.write_bytes(content[:-1]+b'\x01')
            with self.assertRaisesRegex(ValueError,'checksum'):validate_pack(path,media)
            path.write_bytes(content)
            with self.assertRaisesRegex(ValueError,'Incomplete'):validate_pack(path,media,{'other'})
            media['entries']['test']['offset']=36
            with self.assertRaisesRegex(ValueError,'offset'):validate_pack(path,media)

    def test_font_patch_sorted_and_combining_bitmap(self):
        paths=[Path('/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf'),Path('C:/Windows/Fonts/arial.ttf')]
        font=next((p for p in paths if p.exists()),None)
        if not font:self.skipTest('No test IPA font installed')
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'font.c'
            path.write_text('const Glyph font_glyphs[] = {\n{63,8,{0}},\n};\n',encoding='utf-8')
            patch_ipa_font(path,['/θɒŋə n̩/'],font)
            import re
            source=path.read_text(encoding='utf-8')
            rows=re.findall(r'^\{(\d+),(\d+),\{([\d,]+)\}\},',source,re.M)
            codes=[int(row[0]) for row in rows]
            self.assertEqual(codes,sorted(codes));self.assertIn(0x329,codes);self.assertIn(0x3b8,codes)
            mark=next(row for row in rows if int(row[0])==0x329)
            self.assertTrue(any(int(n) for n in mark[2].split(',')))

    def test_generated_media_when_available(self):
        metadata=ROOT/'wordds/media-uk.json'
        if not metadata.exists():self.skipTest('Full Piper generation runs in GitHub Actions')
        words={ascii_key(w) for level in (4,6) for w,_ in read_tsv(ROOT/f'wordds/cet{level}.tsv')}
        media=json.loads(metadata.read_text(encoding='utf-8'))
        validate_pack(ROOT/'wordds/voice-uk.pak',media,words)
        import re
        font=(ROOT/'source/font_data.c').read_text(encoding='utf-8')
        codes={int(n) for n in re.findall(r'^\{(\d+),',font,re.M)}
        for word,item in media['entries'].items():
            self.assertTrue(set(map(ord,item['ipa']))<=codes,word)
        widths={int(c):int(w) for c,w in re.findall(r'^\{(\d+),(\d+),',font,re.M)}
        for word,item in media['entries'].items():
            self.assertLessEqual(sum(widths[ord(c)] for c in item['ipa'] if not 0x300<=ord(c)<=0x36f),448,word)

    def test_generation_to_embedded_index_with_stub_engine(self):
        # Exercise the entire file/metadata pipeline without claiming to test Piper's real pronunciation.
        paths=[Path('/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf'),Path('C:/Windows/Fonts/arial.ttf')]
        font=next((p for p in paths if p.exists()),None)
        if not font:self.skipTest('No test IPA font installed')
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            for sub in ('wordds','source','licenses'):(root/sub).mkdir()
            for level in (4,6):(root/f'wordds/cet{level}.tsv').write_text('test\t测试\n',encoding='utf-8')
            (root/'source/font_data.c').write_text('const Glyph font_glyphs[] = {\n{63,8,{0}},\n};\n',encoding='utf-8')
            calls=[]
            def fake_synthesize(word,path):
                calls.append(word)
                with wave.open(str(path),'wb') as wav:
                    wav.setnchannels(1);wav.setsampwidth(2);wav.setframerate(RATE*2)
                    wav.writeframes(np.tile(np.array([10000]*10+[-10000]*10,dtype='<i2'),100).tobytes())
                return 'tˈɛst'
            engine=SimpleNamespace(cache_key='stub-v2',description='Stub neural engine',synthesize=fake_synthesize,copy_notices=lambda path:None)
            with patch.object(build_media,'ROOT',root),patch.object(build_media,'PiperEngine',return_value=engine),\
                 patch.object(sys,'argv',['build_media.py','--font',str(font)]):
                build_media.main()
                first=(root/'wordds/voice-uk.pak').read_bytes()
                build_media.main()
                self.assertEqual(first,(root/'wordds/voice-uk.pak').read_bytes())
            self.assertEqual(calls,['test']) # The second build reuses verified PCM, not synthesis.
            media=json.loads((root/'wordds/media-uk.json').read_text(encoding='utf-8'))
            validate_pack(root/'wordds/voice-uk.pak',media,{'test'})
            with patch.object(prepare,'ROOT',root):
                prepare.write_builtin({4:[('test','测试')],6:[('test','测试')]},root/'source/demo_data.c',True)
            generated=(root/'source/demo_data.c').read_text(encoding='utf-8')
            self.assertIn('WORDDS_MEDIA_READY',generated);self.assertIn('/tˈɛst/',generated)

if __name__=='__main__':unittest.main()
