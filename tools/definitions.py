"""Conservative sense deduplication: retain POS and distinct qualifiers."""
from __future__ import annotations
import re
import unicodedata
PARTS = r'vt|vi|adj|adv|prep|pron|conj|aux|int|num|art|abbr|det|modal|phr|pl|n|v|a|ad'
POS = re.compile(r'(?<![A-Za-z])((?:'+PARTS+r')\.(?:\s*[&/]\s*(?:'+PARTS+r')\.)*)',re.I)
PAIRS = {'(':')','（':'）','[':']','【':'】','{':'}','〈':'〉','《':'》'}
def pos_name(value: str) -> str:
    names=re.findall(r'[A-Za-z]+',value.lower())
    names=[{'a':'adj','ad':'adv'}.get(n,n) for n in names]
    return '/'.join(dict.fromkeys(names))
def split_top(value: str, separators: str) -> list[str]:
    stack=[];pieces=[];start=0
    for i,ch in enumerate(value):
        if ch in PAIRS: stack.append(PAIRS[ch])
        elif stack and ch==stack[-1]: stack.pop()
        elif not stack and ch in separators:
            pieces.append(value[start:i]);start=i+1
    pieces.append(value[start:]);return pieces
def blocks(value: str) -> list[tuple[str,str]]:
    stack=[];kind='';buf=[];result=[];i=0
    def flush():
        text=re.sub(r'[ \t\r]+',' ',''.join(buf)).strip(' ;；\n')
        if text: result.append((kind,text))
        buf.clear()
    while i<len(value):
        ch=value[i]
        if not stack:
            match=POS.match(value,i)
            if match:
                flush();kind=pos_name(match[0]);i=match.end();continue
            if ch in ';；\n': flush();i+=1;continue
        if ch in PAIRS:stack.append(PAIRS[ch])
        elif stack and ch==stack[-1]:stack.pop()
        buf.append(ch);i+=1
    flush();return result
def normalized(value: str) -> str:
    return re.sub(r'\s+','',unicodedata.normalize('NFKC',value)).strip('.,，、;；。')
def base_and_qualifiers(value: str) -> tuple[str,str]:
    stack=[];base=[];qualifiers=[]
    for ch in value:
        if ch in PAIRS:stack.append(PAIRS[ch]);qualifiers.append(ch)
        elif stack:
            qualifiers.append(ch)
            if ch==stack[-1]:stack.pop()
        else:base.append(ch)
    # Do not collapse wholly parenthesized expressions into the same empty key.
    return normalized(''.join(base)) or normalized(value),normalized(''.join(qualifiers))
def normalize_definition(value: str) -> str:
    groups=[];seen={}
    for kind,clause in blocks(value):
        atoms=[]
        for raw in split_top(clause,',，、'):
            raw=re.sub(r'[ \t\r]+',' ',raw).strip(' ,，、;；。')
            if not raw:continue
            base,qualifier=base_and_qualifiers(raw)
            key=(kind,base);previous=seen.setdefault(key,[]);duplicate=False
            for old in previous:
                if old['key']==normalized(raw):duplicate=True;break
                if not qualifier or not old['qualifier'] or qualifier==old['qualifier']:
                    # Preserve the richer qualified form, but keep two DIFFERENT contexts.
                    if qualifier and not old['qualifier']:
                        old.update(text=raw,key=normalized(raw),qualifier=qualifier)
                    duplicate=True;break
            if duplicate:continue
            atom={'text':raw,'key':normalized(raw),'qualifier':qualifier}
            previous.append(atom);atoms.append(atom)
        if atoms:groups.append((kind,atoms))
    result=[];last_kind=None
    for kind,atoms in groups:
        prefix=('./'.join(kind.split('/'))+'. ') if kind and kind!=last_kind else ''
        result.append(prefix+'，'.join(atom['text'] for atom in atoms))
        last_kind=kind
    return '\n'.join(result)
def escape_tsv(value: str) -> str:
    return value.replace('\\','\\\\').replace('\n','\\n')
def unescape_tsv(value: str) -> str:
    return re.sub(r'\\([n\\])',lambda m:'\n' if m[1]=='n' else '\\',value)
