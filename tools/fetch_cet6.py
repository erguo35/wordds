"""Kept under the old name so the user's existing Actions workflow still works.
Imports ALL source entries for CET4 and CET6, embeds both without 120-word cap.
"""
from pathlib import Path
from urllib.request import Request,urlopen
from urllib.parse import quote
import argparse,json,random,sys,unicodedata,re,hashlib
from prepare import ROOT,read_tsv,write_builtin
BASE='https://raw.githubusercontent.com/KyleBing/english-vocabulary/master/'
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
    return [(word,'；'.join(parts)) for word,parts in records.values()]
def main():
    parser=argparse.ArgumentParser(); parser.add_argument('--alphabetical',action='store_true'); args=parser.parse_args()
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
            temp.write_text('# WORDDS_FULL_V2; community sources; BSD-3-Clause\n'+
                            '\n'.join(w+'\t'+m for w,m in entries)+'\n',encoding='utf-8')
            read_tsv(temp)
        # Also verifies the total on-device RAM budget before committing.
        write_builtin(decks,ROOT/'source/demo_data.c',True)
        for level,temp in staged.items(): temp.replace(ROOT/f'wordds/cet{level}.tsv')
        folder=ROOT/'licenses'; folder.mkdir(exist_ok=True)
        (folder/'CET6-BSD-3-Clause.txt').write_text(license_text,encoding='utf-8')
        manifest={'source':BASE,'counts':{str(k):len(v) for k,v in decks.items()},'sources':receipts,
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
