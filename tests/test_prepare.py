import sys,tempfile,unittest,re,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from prepare import ROOT,read_tsv,fnv,write_builtin
from fetch_cet6 import merge,parse_jsonl,parse_txt
class AssetTests(unittest.TestCase):
    def parse(self,text):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'deck.tsv';path.write_text(text,encoding='utf-8');return read_tsv(path)
    def test_bom(self): self.assertEqual(self.parse('\ufeff#备注\nword\t中文\r\n'),[('word','中文')])
    def test_duplicate(self):
        with self.assertRaises(ValueError): self.parse('a\t甲\na\t乙\n')
    def test_invalid_format(self):
        for value in ['a 中文','a\t','a'*64+'\t中文','a\t中文\t说明','a\t中\x00文']:
            with self.assertRaises(ValueError): self.parse(value)
    def test_hash(self): self.assertEqual(fnv('hello'),0x4f9f2cab)
    def test_all_entries_embedded(self):
        entries=[('w'+str(i),'中文') for i in range(300)]
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'data.c';write_builtin({4:entries,6:entries},path,True)
            code=path.read_text(encoding='utf-8');self.assertIn('w299',code);self.assertNotIn('\\u0000',code)
            self.assertIn('\\000',code);self.assertIn(',300,4,true}',code)
    def test_merge_includes_foundation(self):
        self.assertEqual(merge([('word','甲')],[('Word','乙'),('base','基础')]),[('word','甲\n乙'),('base','基础')])
    def test_jsonl_translation(self):
        raw=(json.dumps({'word':'test','translations':[{'translation':'测试','type':'n'}]},ensure_ascii=False)+'\n').encode()
        self.assertEqual(parse_jsonl(raw),[('test','n. 测试')])
    def test_txt_translation(self): self.assertEqual(parse_txt('word\t中文\n'.encode()),[('word','中文')])
    def test_font_alignment_and_coverage(self):
        source=(ROOT/'source/font_data.c').read_text(encoding='utf-8')
        glyphs={int(c):(int(w),list(map(int,data.split(',')))) for c,w,data in re.findall(r'^\{(\d+),(\d+),\{([\d,]+)\}\},',source,re.M)}
        self.assertEqual(list(glyphs),sorted(glyphs))
        # The x-height of these letters must remain equal: formerly m was squashed.
        bounds=[]
        for ch in 'nmoc':
            width,data=glyphs[ord(ch)];rows=[y for y in range(16) if data[y*2] or data[y*2+1]]
            bounds.append((min(rows),max(rows)))
        self.assertEqual(len(set(bounds)),1)
        for level in (4,6):
            path=ROOT/f'wordds/cet{level}.tsv'
            if not path.exists(): path=ROOT/'wordds/words.tsv'
            for word,meaning in read_tsv(path):
                self.assertTrue(all(ord(ch) in glyphs for ch in word+meaning if ch!='\n'))
        for name in ['main.c','model.c']:
            text=(ROOT/'source'/name).read_text(encoding='utf-8')
            self.assertTrue(all(ord(ch) in glyphs for ch in text if ord(ch)>=128))
if __name__=='__main__': unittest.main()
