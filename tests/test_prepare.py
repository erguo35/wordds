import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from prepare import read_tsv, fnv, write_demo, ROOT

class PreparationTests(unittest.TestCase):
    def parse(self, value):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)/'deck.tsv'
            path.write_text(value, encoding='utf-8')
            return read_tsv(path)

    def test_utf8_bom_and_crlf(self):
        self.assertEqual(self.parse('\ufeff#注释\nword\t中文释义\r\n'), [('word', '中文释义')])

    def test_duplicate_stable_key_rejected(self):
        with self.assertRaises(ValueError): self.parse('word\t甲\nword\t乙\n')

    def test_missing_separator_rejected(self):
        with self.assertRaises(ValueError): self.parse('word 中文\n')

    def test_length_limits(self):
        with self.assertRaises(ValueError): self.parse('a'*64+'\t中文\n')
        with self.assertRaises(ValueError): self.parse('a\t'+'中'*683+'\n')

    def test_no_nul_or_extra_tabs(self):
        with self.assertRaises(ValueError): self.parse('word\t释义\x00\n')
        with self.assertRaises(ValueError): self.parse('word\t释义\t说明\n')

    def test_demo_generation_escapes_c(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)/'demo.c'
            write_demo([('word', '引号"反斜线\\')], path)
            result = path.read_text(encoding='utf-8')
            self.assertIn('\\"', result)
            self.assertIn('\\\\', result)
            self.assertIn('\\n', result)

    def test_fnv_reference(self):
        self.assertEqual(fnv('hello'), 0x4f9f2cab)

    def test_bundled_deck_and_font_coverage(self):
        entries = read_tsv(ROOT/'wordds/words.tsv')
        self.assertGreaterEqual(len(entries), 100)
        import re
        font = (ROOT/'source/font_data.c').read_text(encoding='utf-8')
        codes = [int(x) for x in re.findall(r'^\{(\d+),', font, re.M)]
        self.assertEqual(codes, sorted(set(codes)))
        coverage = set(codes)
        for word, meaning in entries:
            self.assertTrue(all(ord(ch) in coverage for ch in word+meaning))
        for file in ['source/main.c', 'source/model.c']:
            content = (ROOT/file).read_text(encoding='utf-8')
            self.assertTrue(all(ord(ch) in coverage for ch in content if ord(ch) >= 128))

if __name__ == '__main__': unittest.main()
