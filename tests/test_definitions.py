import sys,unittest,re,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from definitions import normalize_definition,escape_tsv,unescape_tsv,blocks,split_top,base_and_qualifiers
from prepare import ROOT,read_tsv,write_builtin
class DefinitionTests(unittest.TestCase):
    def test_reported_congratulate_duplicate_pos(self):
        self.assertEqual(normalize_definition('v. 祝贺，向…道喜；vt. 祝贺，向…道喜'),'vt. 祝贺，向…道喜')
    def test_distinct_transitivity(self):
        self.assertEqual(normalize_definition('vi. 上升；vt. 提高'),'vi. 上升\nvt. 提高')
    def test_same_gloss_combines_transitivity_labels(self):
        self.assertEqual(normalize_definition('vt. 操作；vi. 操作'),'vt./vi. 操作')
    def test_generic_verb_unique_gloss_is_preserved(self):
        self.assertEqual(normalize_definition('v. 移动，推进；vt. 移动'),'v. 推进\nvt. 移动')
    def test_unknown_transitivity_is_not_guessed(self):
        self.assertEqual(normalize_definition('v. 工作'),'v. 工作')
    def test_reported_congratulation_synonyms(self):
        self.assertEqual(normalize_definition('n. 祝贺；祝贺词；贺词；恭喜','congratulation'),'n. 祝贺，恭喜，贺词')
    def test_unclassified_same_pos_stays_together(self):
        self.assertEqual(normalize_definition('n. 祝贺；贺词；恭喜'),'n. 祝贺，贺词，恭喜')
    def test_capitalization_is_not_countability(self):
        self.assertEqual(normalize_definition('n. 代表大会；[C-]国会，议会','congress'),
                         'n. 代表大会\n（首字母大写）国会，议会')
        self.assertEqual(normalize_definition('n. [C]会议'),'n. （可数）会议')
        self.assertEqual(normalize_definition('n. [U]水'),'n. （不可数）水')
    def test_reported_convention(self):
        value='n. 公约，（换俘等）协定；n. 习俗， 惯例； 公约； 会议；n. 习俗，惯例；公约'
        self.assertEqual(normalize_definition(value,'convention'),'n. 习俗，惯例\n公约，（换俘等）协定\n会议')
    def test_punctuation_and_space_dedup(self):
        self.assertEqual(normalize_definition('n. 习俗, 惯例；n. 习俗，惯例'),'n. 习俗，惯例')
    def test_keep_different_pos(self):
        self.assertEqual(normalize_definition('n. 设计；v. 设计'),'n. 设计\nv. 设计')
    def test_keep_different_qualifiers(self):
        self.assertEqual(normalize_definition('n. （建筑）设计；n. （软件）设计'),'n. （建筑）设计\n（软件）设计')
    def test_prefer_richer_qualifier(self):
        self.assertEqual(normalize_definition('n. 协定；n. （换俘等）协定'),'n. （换俘等）协定')
    def test_parenthesis_separators(self):
        self.assertEqual(normalize_definition('n. （人、物）支持者；惯例'),'n. （人、物）支持者\n惯例')
    def test_combined_pos_roundtrip(self):
        value=normalize_definition('vt. & vi. 运行；n. 运行')
        self.assertEqual(value,normalize_definition(value))
    def test_alias_pos_dedup(self):
        self.assertEqual(normalize_definition('a. 大的；adj. 大的'),'adj. 大的')
    def test_tsv_roundtrip(self):
        value='n. 第一义\n第二义\\路径'
        self.assertEqual(unescape_tsv(escape_tsv(value)),value)
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'a.tsv';path.write_text('word\t'+escape_tsv(value)+'\n',encoding='utf-8')
            self.assertEqual(read_tsv(path),[('word',value)])
    def test_all_bundled_definitions_stable(self):
        for level in (4,6):
            entries=read_tsv(ROOT/f'wordds/cet{level}.tsv')
            self.assertEqual(len(entries),4544 if level==4 else 6663)
            for word,meaning in entries:
                self.assertEqual(normalize_definition(meaning,word),meaning,word)
    def test_generated_dictionary_offsets_and_sort(self):
        decks={n:read_tsv(ROOT/f'wordds/cet{n}.tsv') for n in (4,6)}
        packed={n:b''.join((w+'\0'+m+'\0').encode('utf-8') for w,m in entries) for n,entries in decks.items()}
        code=(ROOT/'source/demo_data.c').read_text(encoding='utf-8')
        rows=re.findall(r'^\{cet([46])_data\+(\d+),cet([46])_data\+(\d+),"[^"\n]*",\d+,\d+\},',code,re.M)
        self.assertEqual(len(rows),6663)
        words=[]
        for level,a,level2,b in rows:
            self.assertEqual(level,level2);data=packed[int(level)]
            word=data[int(a):].split(b'\0',1)[0].decode('utf-8')
            meaning=data[int(b):].split(b'\0',1)[0].decode('utf-8')
            self.assertTrue(word and meaning);words.append(word)
        key=lambda word:bytes(c+32 if 65<=c<=90 else c for c in word.encode('utf-8'))
        self.assertEqual(words,sorted(words,key=key));self.assertEqual(len(set(map(key,words))),6663)
        lookup={word.casefold() for word in words}
        self.assertTrue(all(word.casefold() in lookup for entries in decks.values() for word,_ in entries))
if __name__=='__main__':unittest.main()
