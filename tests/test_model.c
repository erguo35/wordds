#define WORDDS_DATA_DIR "test_data"
#include "../source/model.c"
#include <assert.h>
#include <strings.h>
const Glyph font_glyphs[]={{63,8,{0}}};
const unsigned font_count=1;
/* Compare binary-search results against an independent linear reference.
   A legitimate query may have zero results; no particular word is assumed. */
static void check_dictionary_prefix(const char *query) {
    int first,hits,expected=0,expected_first=-1;
    size_t length=strlen(query);
    for (unsigned i=0;i<builtin_dictionary_count;++i) {
        const DictEntry *entry=dictionary_get((int)i);
        assert(entry);
        if (strncasecmp(entry->word,query,length)==0) {
            if (expected_first<0) expected_first=(int)i;
            ++expected;
        }
    }
    dictionary_bounds(query,&first,&hits);
    assert(first>=0&&(unsigned)first<=builtin_dictionary_count);
    assert(hits==expected);
    if (expected) assert(first==expected_first);
}
static void erase_saves(void) {
    const char *files[]={"cet4-0.dat","cet4-1.dat","cet6-0.dat","cet6-1.dat","progress0.dat","progress1.dat"};
    for (unsigned i=0;i<sizeof(files)/sizeof(files[0]);++i) { char p[128];snprintf(p,sizeof(p),WORDDS_DATA_DIR "/%s",files[i]);remove(p); }
}
int main(void) {
    storage_ok=false;assert(activate_deck(6));assert(word_count>=100);
    /* Dictionary search is independent of the selected learning deck and progress. */
    int first,hits,first2,hits2;Progress *saved_pointer=progress;int saved_level=current_level;
    dictionary_bounds("convention",&first,&hits);assert(hits>=1);
    const DictEntry *found=dictionary_get(first);assert(found&&strcmp(found->word,"convention")==0);
    assert(dictionary_exact("CONVENTION")==found);
    assert(dictionary_exact("conven")==NULL);
    assert(dictionary_exact("zzzzzz-not-a-word")==NULL);
    assert(strchr(found->meaning,'\n'));
    dictionary_bounds("CONV",&first,&hits);dictionary_bounds("conv",&first2,&hits2);
    assert(first==first2&&hits==hits2);
    check_dictionary_prefix("run");
    check_dictionary_prefix("conven");
    check_dictionary_prefix("CONV");
    check_dictionary_prefix("zzzzzz-not-a-word");
    check_dictionary_prefix("");
    for (unsigned i=0;i<builtin_dictionary_count;i+=997) {
        char prefix[4];const char *word=dictionary_get((int)i)->word;
        size_t n=strlen(word);if (n>3) n=3;
        memcpy(prefix,word,n);prefix[n]=0;check_dictionary_prefix(prefix);
    }
    dictionary_bounds("zzzzzz-not-a-word",&first,&hits);assert(hits==0);
    dictionary_bounds("",&first,&hits);assert(first==0&&(unsigned)hits==builtin_dictionary_count);
    assert(dictionary_get(-1)==NULL&&dictionary_get((int)builtin_dictionary_count)==NULL);
    assert(current_level==saved_level&&progress==saved_pointer&&progress[0].correct==0&&progress[0].wrong==0);
    assert(select_next(-1,0,1700000000u)==0);
    grade_word(0,false,1700000000u);assert(progress[0].marked&&progress[0].wrong==1);
    assert(progress[0].due==1700000060u);assert(count_marked()==1);
    grade_word(0,true,1700000061u);assert(progress[0].marked); /* Never silently drop a correct review. */
    assert(progress[0].due==1700086461u);
    mark_word(0,false);assert(count_marked()==0&&notebook_next(-1,1)==-1);
    assert(activate_deck(4));assert(progress[0].wrong==0);grade_word(1,false,1700000000u);
    assert(activate_deck(6));assert(progress[0].wrong==1&&!progress[0].marked); /* No-SD session survives deck switches. */
    mark_word(0,true);mark_word(2,true);assert(notebook_next(0,1)==2);assert(notebook_next(2,-1)==0);
    assert(word_id("hello")==0x4f9f2cabu);
    const char *s="A\xE4\xB8\xAD\xF0\x9F\x98\x80";
    assert(next_utf8(&s)=='A');assert(next_utf8(&s)==0x4e2d);assert(next_utf8(&s)==0x1f600);
    const char *bad="\xE4";assert(next_utf8(&bad)=='?');assert(next_utf8(&bad)==0);
    storage_ok=true;erase_saves();assert(probe_storage());assert(save_progress());
    Progress old=progress[0];grade_word(0,false,1700000200u);assert(save_progress());
    memset(progress,0,sizeof(caches[1]));load_progress();assert(progress[0].wrong==2&&progress[0].marked);
    FILE *f=fopen(WORDDS_DATA_DIR "/cet6-1.dat","wb");assert(f);fputs("interrupted",f);fclose(f);
    memset(progress,0,sizeof(caches[1]));load_progress();assert(progress[0].wrong==old.wrong&&progress[0].marked==old.marked);
    assert(activate_deck(4));assert(progress[1].wrong==1);assert(save_progress());
    memset(progress,0,sizeof(caches[0]));load_progress();assert(progress[1].wrong==1);assert(progress[0].wrong==0);
    /* The same word on another level has its own progress, even if files are copied. */
    uint32_t seq;unsigned n;bool legacy;
    assert(read_save(WORDDS_DATA_DIR "/cet6-0.dat",&seq,&n,&legacy)==NULL);
    erase_saves();assert(activate_deck(6));
    /* Migrate original WDS2 progress, auto-collecting historical mistakes. */
    unsigned char payload[16]={0},header[20]={0};
    put32(payload,words[0].id);payload[10]=3;
    memcpy(header,"WDS2",4);put32(header+4,9);put32(header+8,1);
    put32(header+12,checksum(payload,16));put32(header+16,9u^1u^0x57445332u);
    f=fopen(WORDDS_DATA_DIR "/progress0.dat","wb");assert(f);
    assert(fwrite(header,1,20,f)==20&&fwrite(payload,1,16,f)==16);fclose(f);
    memset(progress,0,sizeof(caches[1]));load_progress();
    assert(progress[0].wrong==3&&progress[0].marked&&progress_dirty);
    assert(save_progress());assert(!progress_dirty);
    f=fopen(WORDDS_DATA_DIR "/progress0.dat","rb");assert(f);fclose(f); /* Original preserved. */
    erase_saves();puts("CET4/CET6, notebook, migration and save recovery tests passed");return 0;
}
