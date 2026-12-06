"""Fetch the openly licensed CET6 shuffled TXT and preserve its license."""
from pathlib import Path
from urllib.request import Request, urlopen
from urllib.parse import quote
import argparse
import random
import sys
from prepare import read_tsv, ROOT

BASE = 'https://raw.githubusercontent.com/KyleBing/english-vocabulary/master/'

def download(name: str) -> bytes:
    request = Request(BASE + quote(name), headers={'User-Agent': 'WordDS/0.1'})
    with urlopen(request, timeout=45) as response:
        return response.read(4 * 1024 * 1024)

def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--alphabetical', action='store_true')
    args = parser.parse_args()
    # Fetch both first. A network failure never replaces the existing deck.
    raw = download('4 六级-乱序.txt').decode('utf-8-sig')
    license_text = download('LICENSE').decode('utf-8-sig')
    if 'Redistribution and use' not in license_text:
        raise ValueError('未识别词库许可，请人工核对来源')
    seen = set()
    entries = []
    for line in raw.splitlines():
        if not line.strip(): continue
        fields = line.split('\t', 1)
        if len(fields) != 2:
            raise ValueError('远程词库格式已变化；没有修改本地词库')
        word, meaning = (field.strip() for field in fields)
        if word in seen: continue
        seen.add(word)
        entries.append((word, meaning.replace('\t', ' ')))
    if len(entries) < 1000:
        raise ValueError('远程词库不足1000条；没有修改本地词库')
    entries.sort()
    if not args.alphabetical:
        random.Random(20261206).shuffle(entries)
    destination = ROOT/'wordds/words.tsv'
    temp = destination.with_suffix('.tmp')
    try:
        temp.write_text('# CET6; KyleBing/english-vocabulary; BSD-3-Clause\n' +
                        '\n'.join(word+'\t'+meaning for word, meaning in entries)+'\n', encoding='utf-8')
        validated = read_tsv(temp)
        folder = ROOT/'licenses'
        folder.mkdir(exist_ok=True)
        (folder/'CET6-BSD-3-Clause.txt').write_text(license_text, encoding='utf-8')
        temp.replace(destination)
    finally:
        if temp.exists(): temp.unlink()
    print(f'已导入 {len(validated)} 词；来源 {BASE}；这是社区六级词库，并非官方完整性认证。')

if __name__ == '__main__':
    try:
        main()
    except Exception as exc:
        print(f'导入失败：{exc}', file=sys.stderr)
        sys.exit(1)
