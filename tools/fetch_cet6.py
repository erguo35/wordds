"""Kept under the old name so the user's existing Actions workflow still works.
Imports ALL source entries for CET4 and CET6, embeds both without 120-word cap.
"""
from pathlib import Path
from urllib.request import Request,urlopen
from urllib.parse import quote
import argparse,json,random,sys,unicodedata,re,hashlib
from prepare import ROOT,read_tsv,write_builtin
from definitions import normalize_definition,escape_tsv
BASE='https://raw.githubusercontent.com/KyleBing/english-vocabulary/master/'
def tsv_digest(path):
    return hashlib.sha256(path.read_bytes().replace(b'\r\n',b'\n')).hexdigest()
def download(name):
    with urlopen(Request(BASE+quote(name),headers={'User-Agent':'WordDS/2.0'}),timeout=45) as response:
        raw=response.read(16*1024*1024+1)
    if len(raw)>16*1024*1024: raise ValueError('上游文件超过16 MiB')
    return raw
def clean_word(value):
    return re.sub(r'\s+',' ',unicodedata.normalize('NFKC',value).replace('’',"'").replace('‘',"'").replace('–','-').replace('—','-')).strip()
def clean_meaning(value): return re.sub(r'\s+',' ',value).strip()
def parse_txt(raw):
    entries=[]
    for line in raw.decode('utf-8-sig').splitlines():
        if not line.strip() or line.startswith('#'): continue
        if '\t' not in line: raise ValueError('上游TXT格式变化')
        word,meaning=line.split('\t',1)
        entries.append((clean_word(word),clean_meaning(meaning)))
    return entries
def parse_jsonl(raw):
    entries=[]
    for line in raw.decode('utf-8-sig').splitlines():
        if not line.strip(): continue
        obj=json.loads(line); parts=[]
        for item in obj['translations']:
            translation=item['translation']; kind=item.get('type','')
            if not isinstance(translation,str): raise ValueError('上游释义字段类型变化')
            parts.append((kind.rstrip('.')+'. ' if kind else '')+translation)
        entries.append((clean_word(obj['word']),clean_meaning('；'.join(parts))))
    return entries
def merge(*groups):
    records={}
    for group in groups:
        for word,meaning in group:
            if not word or not meaning: raise ValueError('上游包含空词条或释义')
            key=word.casefold()
            if key not in records: records[key]=[word,[]]
            if meaning not in records[key][1]: records[key][1].append(meaning)
    return [(word,normalize_definition('；'.join(parts),word)) for word,parts in records.values()]

def use_cached_decks():
    path=ROOT/'wordds/deck-manifest.json'
    if not path.exists(): return False
    manifest=json.loads(path.read_text(encoding='utf-8'))
    if manifest.get('format')!=22: return False
    decks={}
    for level in (4,6):
        file=ROOT/f'wordds/cet{level}.tsv'
        expected=manifest['decks'][str(level)]
        if tsv_digest(file)!=expected['tsv_sha256']:
            raise ValueError(f'CET{level}词表校验值变化，请核对修改并更新清单')
        decks[level]=read_tsv(file)
        if len(decks[level])!=expected['count']: raise ValueError('缓存词库数量不符')
        if any(normalize_definition(m,w)!=m for w,m in decks[level]): raise ValueError('缓存释义尚未去重')
    if not (ROOT/'licenses/CET6-BSD-3-Clause.txt').exists(): raise ValueError('缺少词库许可证')
    write_builtin(decks,ROOT/'source/demo_data.c',True)
    (ROOT/'wordds/words.tsv').write_text('# WordDS 2.3: vocabulary and dictionary are embedded in wordds.nds.\n',encoding='utf-8')
    print('Using verified, bundled full word lists. Network download is not required.')
    print(json.dumps(manifest,ensure_ascii=False,indent=2))
    return True
def main():
    parser=argparse.ArgumentParser(); parser.add_argument('--alphabetical',action='store_true')
    parser.add_argument('--refresh',action='store_true',help='Download upstream again instead of using verified bundled full decks')
    args=parser.parse_args()
    if not args.refresh and use_cached_decks(): return
    source_names={4:['3 四级-乱序.txt','full_line_jsonl/simple/正序/四级.jsonl'],
                  6:['4 六级-乱序.txt','full_line_jsonl/simple/正序/六级.jsonl']}
    groups={}; receipts=[]
    # Download and validate everything before replacing either local deck.
    license_text=download('LICENSE').decode('utf-8-sig')
    if 'Redistribution and use' not in license_text: raise ValueError('未识别上游BSD许可')
    for level,names in source_names.items():
        lists=[]
        for name in names:
            raw=download(name); data=parse_jsonl(raw) if name.endswith('.jsonl') else parse_txt(raw)
            if len(data)<1000: raise ValueError(f'上游词库异常：{name}')
            lists.append(data); receipts.append({'path':name,'entries':len(data),'sha256':hashlib.sha256(raw).hexdigest()})
        groups[level]=merge(*lists)
    # Six-level study includes the four-level foundation, rather than just extra CET6 words.
    decks={4:groups[4],6:merge(groups[6],groups[4])}
    if len(decks[4])<3500 or len(decks[6])<4500: raise ValueError('词库数量异常；没有覆盖本地文件')
    staged={}
    try:
        for level,entries in decks.items():
            entries.sort(key=lambda x:x[0].casefold())
            if not args.alphabetical: random.Random(20261206+level).shuffle(entries)
            temp=ROOT/f'wordds/cet{level}.tmp'; staged[level]=temp
            temp.write_text('# WORDDS_FULL_V22; community sources; BSD-3-Clause\n'+
                            '\n'.join(w+'\t'+escape_tsv(m) for w,m in entries)+'\n',encoding='utf-8')
            read_tsv(temp)
        # Also verifies the total on-device RAM budget before committing.
        write_builtin(decks,ROOT/'source/demo_data.c',True)
        for level,temp in staged.items(): temp.replace(ROOT/f'wordds/cet{level}.tsv')
        folder=ROOT/'licenses'; folder.mkdir(exist_ok=True)
        (folder/'CET6-BSD-3-Clause.txt').write_text(license_text,encoding='utf-8')
        manifest={'format':22,'source':BASE,'counts':{str(k):len(v) for k,v in decks.items()},'sources':receipts,
                  'decks':{str(k):{'count':len(v),'tsv_sha256':tsv_digest(ROOT/f'wordds/cet{k}.tsv')} for k,v in decks.items()},
                  'note':'All source entries imported and case-insensitively deduplicated; CET6 includes CET4 foundation.'}
        (ROOT/'wordds/deck-manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
        # Legacy workflow uploads words.tsv. Provide the manifest there, NOT a stale 120-word deck.
        (ROOT/'wordds/words.tsv').write_text('# Vocabulary is now fully embedded in wordds.nds.\n# CET4='+str(len(decks[4]))+' CET6='+str(len(decks[6]))+'\n',encoding='utf-8')
    finally:
        for temp in staged.values():
            if temp.exists(): temp.unlink()
    print(json.dumps(manifest,ensure_ascii=False,indent=2))
if __name__=='__main__':
    try: main()
    except Exception as exc:
        print(f'完整词库导入失败：{exc}。停止构建，不会发布120词示例版。',file=sys.stderr); sys.exit(1)
