#define WORDDS_DATA_DIR "test_data"
#include "../source/model.c"
#include "../source/daily.c"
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
    const char *files[]={"cet4-0.dat","cet4-1.dat","cet6-0.dat","cet6-1.dat","cet4-v4-0.dat","cet4-v4-1.dat","cet6-v4-0.dat","cet6-v4-1.dat","cet4-daily-0.dat","cet4-daily-1.dat","cet6-daily-0.dat","cet6-daily-1.dat","progress0.dat","progress1.dat"};
    for (unsigned i=0;i<sizeof(files)/sizeof(files[0]);++i) { char p[128];snprintf(p,sizeof(p),WORDDS_DATA_DIR "/%s",files[i]);remove(p); }
}
static void test_sequential_reset_and_mixing(void) {
    assert(current_level==6);
    /* WDS3 migration discards obsolete dates and leaves the new switch disabled. */
    erase_saves();
    unsigned char old_record[16]={0},old_header[20]={0};
    put32(old_record,words[0].id);put32(old_record+4,0xffffffffu);
    old_record[8]=2;old_record[10]=1;old_record[12]=0;old_record[13]=1;
    memcpy(old_header,"WDS3",4);put32(old_header+4,30);put32(old_header+8,1);
    put32(old_header+12,checksum(old_record,16));put32(old_header+16,30u^1u^0x57445332u^(6u<<24));
    FILE *f=fopen(WORDDS_DATA_DIR "/cet6-0.dat","wb");assert(f);
    assert(fwrite(old_header,1,20,f)==20&&fwrite(old_record,1,16,f)==16);assert(!fclose(f));
    load_progress();
    assert(progress[0].studied&&progress[0].pending&&progress[0].marked);
    assert(progress[0].correct==2&&progress[0].wrong==1&&!mixed_review_enabled());
    assert(select_next(-1,0)==1); /* A date, including UINT32_MAX, has no role. */
    assert(reset_current_deck());assert(count_studied()==0&&count_pending()==0&&progress[0].marked);
    f=fopen(WORDDS_DATA_DIR "/cet6-0.dat","rb");assert(f);fclose(f); /* Original WDS3 file remains intact. */
    assert(!mixed_review_enabled()&&select_next(-1,0)==0);
    grade_word(0,false);assert(select_next(0,0)==1);
    set_mixed_review(true);
    /* Five additional NEW words before the old mistake becomes eligible. */
    for (int i=1;i<=5;++i) { assert(select_next(-1,0)==i);grade_word(i,true); }
    assert(select_next(-1,0)==0);assert(select_next(-1,0)==0); /* Merely viewing is not an answer. */
    grade_word(0,true);assert(!progress[0].pending&&progress[0].marked&&select_next(0,0)==6);
    grade_word(6,false);
    for (int i=7;i<=11;++i) { assert(select_next(-1,0)==i);grade_word(i,true); }
    assert(select_next(-1,0)==6);grade_word(6,false);
    assert(select_next(-1,0)==12); /* Never immediately repeat a failed insertion. */
    for (int i=12;i<=16;++i) { assert(select_next(-1,0)==i);grade_word(i,true); }
    assert(select_next(-1,0)==6);grade_word(6,true);assert(!progress[6].pending);
    set_mixed_review(false);grade_word(17,false);
    for (int i=18;i<=22;++i) { assert(select_next(-1,0)==i);grade_word(i,true); }
    assert(progress[17].pending&&select_next(-1,0)==23); /* Disabled means no insertions. */
    set_mixed_review(true);grade_word(23,true);assert(new_since_retry[1]==1);
    assert(save_progress());
    memset(progress,0,sizeof(caches[1]));mixed_enabled[1]=false;new_since_retry[1]=0;new_serial[1]=0;
    load_progress();assert(mixed_review_enabled()&&new_since_retry[1]==1&&progress[17].pending);
    assert(select_next(-1,0)==24);
    grade_word(17,true);assert(!progress[17].pending&&progress[17].marked);assert(save_progress());
    memset(progress,0,sizeof(caches[1]));load_progress();assert(!progress[17].pending);
    int marked=count_marked();assert(reset_current_deck());
    assert(count_studied()==0&&count_pending()==0&&count_marked()==marked&&mixed_review_enabled());
    assert(select_next(-1,0)==0);
    /* Both save slots carry the reset, so normal backup recovery also stays reset. */
    for (int slot=0;slot<2;++slot) {
        char path[192];save_path(path,sizeof(path),slot,false);
        uint32_t seq;unsigned count,flags;int format;
        unsigned char *records=read_save(path,&seq,&count,&format,&flags);
        assert(records&&format==4&&(flags&1u));
        for (unsigned i=0;i<count;++i) assert(!records[i*16+12]&&!records[i*16+14]);
        free(records);
    }
    assert(activate_deck(4));assert(progress[1].wrong==1&&!mixed_review_enabled());
    assert(activate_deck(6));assert(count_studied()==0&&mixed_review_enabled());
    /* Finishing the fresh list ends the pass even when an unresolved mistake remains. */
    for (int i=0;i<word_count;++i) grade_word(i,i!=0);
    assert(progress[0].pending&&select_next(-1,0)==-1);
    assert(reset_current_deck());assert(select_next(-1,0)==0);
}
static void forget_daily_cache(int d) {
    memset(daily_bits[d],0,DAILY_BYTES);daily_dates[d]=0;daily_loaded[d]=false;daily_dirty[d]=false;
    daily_sequences[d]=0;daily_slots[d]=-1;
}
static void test_calendar_and_daily_counts(void) {
    assert(current_level==6);set_calendar_day(20261207u);
    assert(calendar_day_key()==20261207u&&count_practiced_today()==0);
    grade_word(0,true);assert(count_practiced_today()==1);
    grade_word(0,false);assert(count_practiced_today()==1); /* One unique word, even after another answer. */
    int first,hits;dictionary_bounds("conven",&first,&hits);assert(count_practiced_today()==1);
    int next=select_next(-1,0);bool pending=progress[0].pending;
    set_calendar_day(20261208u);assert(count_practiced_today()==0);
    assert(select_next(-1,0)==next&&progress[0].pending==pending); /* Calendar never schedules learning. */
    grade_word(0,true);grade_word(1,false);assert(count_practiced_today()==2);
    assert(save_progress());forget_daily_cache(1);load_daily_progress();assert(count_practiced_today()==2);
    assert(reset_current_deck());assert(count_studied()==0&&count_practiced_today()==2);
    grade_word(0,true);assert(count_practiced_today()==2); /* Restarting the pass does not inflate today's count. */
    assert(activate_deck(4));assert(count_practiced_today()==0);grade_word(0,true);assert(count_practiced_today()==1);assert(save_progress());
    assert(activate_deck(6));assert(count_practiced_today()==2);
    set_calendar_day(20261209u);assert(count_practiced_today()==0);assert(save_progress());
    grade_word(0,true);assert(count_practiced_today()==1);assert(save_progress());
    grade_word(1,true);assert(count_practiced_today()==2);assert(save_progress());
    char path[192];daily_path(path,sizeof(path),daily_slots[1]);FILE *f=fopen(path,"wb");assert(f);fputs("interrupted",f);fclose(f);
    forget_daily_cache(1);load_daily_progress();assert(count_practiced_today()==1); /* Recover prior valid daily backup. */
    set_calendar_day(20260230u);assert(!calendar_day_key()&&count_practiced_today()==0);
    record_daily_word(2);set_calendar_day(20261209u);assert(count_practiced_today()==1);
    set_calendar_day(20240229u);assert(calendar_day_key()==20240229u);
    set_calendar_day(21000229u);assert(!calendar_day_key());
    /* Answers recorded without storage merge with disk after storage returns. */
    set_calendar_day(20261209u);assert(count_practiced_today()==1);
    storage_ok=false;grade_word(2,true);assert(count_practiced_today()==2);
    daily_loaded[1]=false;storage_ok=true;load_daily_progress();assert(count_practiced_today()==2);
    assert(save_progress());forget_daily_cache(1);load_daily_progress();assert(count_practiced_today()==2);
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
    assert(select_next(-1,0)==0);
    grade_word(0,false);assert(progress[0].marked&&progress[0].wrong==1);
    assert(progress[0].pending&&progress[0].studied);assert(count_marked()==1);
    assert(!mixed_review_enabled()&&select_next(0,0)==1);
    grade_word(0,true);assert(progress[0].marked); /* Never silently drop a correct review. */
    assert(!progress[0].pending);
    mark_word(0,false);assert(count_marked()==0&&notebook_next(-1,1)==-1);
    assert(activate_deck(4));assert(progress[0].wrong==0);grade_word(1,false);
    assert(activate_deck(6));assert(progress[0].wrong==1&&!progress[0].marked); /* No-SD session survives deck switches. */
    mark_word(0,true);mark_word(2,true);assert(notebook_next(0,1)==2);assert(notebook_next(2,-1)==0);
    assert(word_id("hello")==0x4f9f2cabu);
    const char *s="A\xE4\xB8\xAD\xF0\x9F\x98\x80";
    assert(next_utf8(&s)=='A');assert(next_utf8(&s)==0x4e2d);assert(next_utf8(&s)==0x1f600);
    const char *bad="\xE4";assert(next_utf8(&bad)=='?');assert(next_utf8(&bad)==0);
    storage_ok=true;erase_saves();assert(probe_storage());assert(save_progress());
    Progress old=progress[0];grade_word(0,false);assert(save_progress());
    memset(progress,0,sizeof(caches[1]));load_progress();assert(progress[0].wrong==2&&progress[0].marked);
    FILE *f=fopen(WORDDS_DATA_DIR "/cet6-v4-1.dat","wb");assert(f);fputs("interrupted",f);fclose(f);
    memset(progress,0,sizeof(caches[1]));load_progress();assert(progress[0].wrong==old.wrong&&progress[0].marked==old.marked);
    assert(activate_deck(4));assert(progress[1].wrong==1);assert(save_progress());
    memset(progress,0,sizeof(caches[0]));load_progress();assert(progress[1].wrong==1);assert(progress[0].wrong==0);
    /* The same word on another level has its own progress, even if files are copied. */
    uint32_t seq;unsigned n,options;int format;
    assert(read_save(WORDDS_DATA_DIR "/cet6-v4-0.dat",&seq,&n,&format,&options)==NULL);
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
    test_sequential_reset_and_mixing();
    test_calendar_and_daily_counts();
    erase_saves();puts("CET4/CET6, notebook, migration and save recovery tests passed");return 0;
}
