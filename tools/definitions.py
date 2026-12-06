"""Conservative sense deduplication: retain POS and distinct qualifiers."""
from __future__ import annotations
import re
import unicodedata
import json
from pathlib import Path
from functools import lru_cache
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
def _deduplicate(value: str) -> str:
    groups=[];seen={}
    parsed=blocks(value)
    # Prefer a supplied, specific transitivity label to an identical generic v.
    # Never infer vt/vi for source entries that only say v.
    specific={normalized(raw) for kind,clause in parsed
              if set(kind.split('/'))&{'vt','vi'}
              for raw in split_top(clause,',，、') if normalized(raw)}
    for kind,clause in parsed:
        atoms=[]
        for raw in split_top(clause,',，、'):
            raw=re.sub(r'[ \t\r]+',' ',raw).strip(' ,，、;；。')
            if not raw:continue
            if kind=='v' and normalized(raw) in specific:continue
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
    combined=[]
    for kind,atoms in groups:
        if set(kind.split('/'))<={'vt','vi'}:
            signature=frozenset(atom['key'] for atom in atoms)
            for i,(old_kind,old_atoms) in enumerate(combined):
                if set(old_kind.split('/'))<={'vt','vi'} and frozenset(atom['key'] for atom in old_atoms)==signature:
                    combined[i]=('/'.join(dict.fromkeys(old_kind.split('/')+kind.split('/'))),old_atoms)
                    break
            else:combined.append((kind,atoms))
        else:combined.append((kind,atoms))
    result=[];last_kind=None
    for kind,atoms in combined:
        prefix=('./'.join(kind.split('/'))+'. ') if kind and kind!=last_kind else ''
        result.append(prefix+'，'.join(atom['text'] for atom in atoms))
        last_kind=kind
    return '\n'.join(result)

def usage_labels(value: str) -> str:
    # [C-] is a capitalization cue, distinct from countability [C].
    value=re.sub(r'\[\s*[A-Z]\s*[-~～]\s*\]','（首字母大写）',value)
    value=re.sub(r'\[\s*C\s*[/,]\s*U\s*\]','（可数或不可数）',value,flags=re.I)
    value=re.sub(r'\[\s*C\s*\]','（可数）',value)
    value=re.sub(r'\[\s*U\s*\]','（不可数）',value)
    return value

@lru_cache(maxsize=1)
def reviewed_groups():
    return json.loads(Path(__file__).with_name('sense_groups.json').read_text(encoding='utf-8'))

def normalize_definition(value: str, word: str | None = None) -> str:
    if word:
        curated=reviewed_groups()
        if word.casefold() in curated: return curated[word.casefold()]
    clean=_deduplicate(usage_labels(value))
    # A semicolon alone is NOT semantic evidence for a new paragraph.
    # Keep unclassified same-POS glosses together. Explicit curated senses,
    # POS changes and clear capitalization contexts retain hard breaks.
    paragraphs=[];last_kind=None;last_context=None
    for kind,text in blocks(clean):
        qualifier=re.match(r'^[（(]([^）)]+)[）)]',text)
        context=qualifier[1] if qualifier and qualifier[1] not in ('可数','不可数','可数或不可数') else ''
        if paragraphs and kind==last_kind and context==last_context:
            paragraphs[-1]+='，'+text
        else:
            prefix=('./'.join(kind.split('/'))+'. ') if kind and kind!=last_kind else ''
            paragraphs.append(prefix+text)
        last_kind=kind;last_context=context
    return '\n'.join(paragraphs)
def escape_tsv(value: str) -> str:
    return value.replace('\\','\\\\').replace('\n','\\n')
def unescape_tsv(value: str) -> str:
    return re.sub(r'\\([n\\])',lambda m:'\n' if m[1]=='n' else '\\',value)
