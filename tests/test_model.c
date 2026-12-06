/* Run from project root. Exercises the actual C model without DS hardware. */
#define WORDDS_DATA_DIR "test_data"
#include "../source/model.c"
#include <assert.h>
const Glyph font_glyphs[] = {{63, 8, {0}}};
const unsigned font_count = 1;
int main(void) {
    storage_ok = false;
    assert(load_deck()); assert(word_count >= 100);
    assert(select_next(-1, 0, 1700000000u) == 0);
    grade_word(0, false, 1700000000u);
    assert(progress[0].due == 1700000060u);
    assert(progress[0].level == 0 && progress[0].wrong == 1);
    assert(select_next(0, 1, 1700000000u) == 0);
    assert(select_next(0, 0, 1700000061u) == 0);
    grade_word(0, true, 1700000061u);
    assert(progress[0].due == 1700086461u);
    assert(select_next(0, 1, 1700000061u) == -1);
    assert(select_next(0, 0, 1700000061u) == 1);
    for (int i = 0; i < 10; ++i) grade_word(0, true, 1700000061u);
    assert(progress[0].level == 7);
    assert(progress[0].due == 1700000061u + 60u * 86400u);
    assert(word_id("hello") == 0x4f9f2cabu);
    const char *s = "A\xE4\xB8\xAD\xF0\x9F\x98\x80";
    assert(next_utf8(&s) == 'A'); assert(next_utf8(&s) == 0x4E2D);
    assert(next_utf8(&s) == 0x1F600); assert(next_utf8(&s) == 0);
    const char *bad = "\xE4";
    assert(next_utf8(&bad) == '?'); assert(next_utf8(&bad) == 0);
    storage_ok = true;
    remove(WORDDS_DATA_DIR "/progress0.dat"); remove(WORDDS_DATA_DIR "/progress1.dat");
    assert(save_progress()); /* slot 0 */
    Progress previous = progress[0];
    grade_word(0, false, 1700000200u);
    assert(save_progress()); /* slot 1 */
    unsigned char *latest; uint32_t seq; unsigned count;
    latest = read_save(WORDDS_DATA_DIR "/progress1.dat", &seq, &count);
    assert(latest && count == (unsigned)word_count); free(latest);
    memset(progress, 0, sizeof(progress)); load_progress();
    assert(progress[0].wrong == 2 && progress[0].level == 0);
    FILE *f = fopen(WORDDS_DATA_DIR "/progress1.dat", "wb"); assert(f);
    fputs("interrupted write", f); fclose(f);
    memset(progress, 0, sizeof(progress)); load_progress();
    assert(progress[0].correct == previous.correct && progress[0].wrong == previous.wrong);
    /* Reorder words and ensure stable word IDs retain the correct progress. */
    Word temp = words[0]; words[0] = words[1]; words[1] = temp;
    memset(progress, 0, sizeof(progress)); load_progress();
    assert(progress[1].correct == previous.correct);
    assert(progress[0].correct == 0);
    remove(WORDDS_DATA_DIR "/progress0.dat"); remove(WORDDS_DATA_DIR "/progress1.dat");
    puts("C model tests passed");
    return 0;
}
