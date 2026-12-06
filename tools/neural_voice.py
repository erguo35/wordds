"""Build-time Piper adapter. No neural model/engine is linked into the DS app."""
from pathlib import Path
import hashlib
import importlib.metadata
import json
import urllib.request
import wave

SETTINGS={'length_scale':1.08,'noise_scale':0.5,'noise_w_scale':0.6,'normalize_audio':True,'volume':0.9}

def checked_file(path,expected):
    if not path.exists() or path.stat().st_size!=expected['size']:return False
    digest=hashlib.md5(usedforsecurity=False)
    with path.open('rb') as source:
        for chunk in iter(lambda:source.read(1024*1024),b''):digest.update(chunk)
    return digest.hexdigest()==expected['md5']

def fetch_model(directory,spec):
    directory.mkdir(parents=True,exist_ok=True)
    for name,expected in spec['files'].items():
        target=directory/name
        if checked_file(target,expected):continue
        temporary=target.with_suffix(target.suffix+'.download')
        error=None
        for attempt in range(3):
            try:
                request=urllib.request.Request(spec['base_url']+name+'?download=true',headers={'User-Agent':'WordDS-voice-build/2.4'})
                with urllib.request.urlopen(request,timeout=60) as source,temporary.open('wb') as output:
                    for chunk in iter(lambda:source.read(1024*1024),b''):output.write(chunk)
                if not checked_file(temporary,expected):raise ValueError('Downloaded voice file checksum/size mismatch: '+name)
                temporary.replace(target);break
            except (OSError,ValueError) as exc:
                error=exc
                print(f'Voice download retry {attempt+1}/3: {name}: {exc}',flush=True)
        else:raise RuntimeError('Cannot download verified Piper voice; no fallback to old robotic voice') from error
    return directory/(spec['voice']+'.onnx')

class PiperEngine:
    def __init__(self,root):
        self.root=root
        self.spec=json.loads((root/'tools/model-spec.json').read_text(encoding='utf-8'))
        identity={'spec':self.spec,'settings':SETTINGS,'piper':'1.3.0','pcm':'s16le-22050-v2'}
        self.cache_key=hashlib.sha256(json.dumps(identity,sort_keys=True).encode()).hexdigest()[:24]
        self.description='Piper 1.3.0 / '+self.spec['voice']
        self.voice=None;self.model_directory=root/'.voice-models'/self.spec['voice']

    def load(self):
        if self.voice is not None:return
        try:
            from piper import PiperVoice,SynthesisConfig
        except ImportError as exc:
            raise RuntimeError('Install tools/requirements-voice.txt in the SAME Python used for this build') from exc
        if importlib.metadata.version('piper-tts')!='1.3.0':raise RuntimeError('This voice builder requires pinned piper-tts 1.3.0')
        model=fetch_model(self.model_directory,self.spec)
        config=json.loads(model.with_suffix('.onnx.json').read_text(encoding='utf-8'))
        if config['audio']['sample_rate']!=22050 or config['language']['code']!='en_GB':
            raise ValueError('Model is not the selected 22050Hz British voice')
        self.voice=PiperVoice.load(str(model))
        self.synthesis_config=SynthesisConfig(**SETTINGS)

    def synthesize(self,word,wav_path):
        self.load()
        # The same model phonemizer supplies IPA and the pronunciation used for audio.
        phonemes=self.voice.phonemize(word)
        ipa=' '.join(''.join(sentence) for sentence in phonemes)
        with wave.open(str(wav_path),'wb') as output:
            self.voice.synthesize_wav(word,output,syn_config=self.synthesis_config)
        return ipa

    def copy_notices(self,destination):
        card=self.model_directory/'MODEL_CARD'
        if card.exists():(destination/'Piper-Cori-MODEL_CARD.txt').write_bytes(card.read_bytes())
        (destination/'Piper-voice-source.json').write_text(json.dumps(self.spec,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
