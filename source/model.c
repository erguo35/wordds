#include "model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef WORDDS_DATA_DIR
#define WORDDS_DATA_DIR "/wordds"
#endif
#define INDEX_SIZE 32768
#define MIX_SPACING 5u
Word words[MAX_WORDS];
static Progress caches[2][MAX_WORDS];
Progress *progress = caches[1];
static int16_t word_index[INDEX_SIZE];
static bool initialized[2], cached_save_ok[2], dirty[2];
static uint32_t sequences[2];
static int active_slots[2] = {-1, -1};
static bool mixed_enabled[2];
static unsigned new_serial[2], new_since_retry[2];
static int retry_cursor[2] = {-1, -1};
int word_count, current_level;
bool storage_ok, save_ok, progress_dirty;
const char *deck_label = "";
static int deck_number(void) { return current_level == 4 ? 0 : 1; }
uint32_t word_id(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}
static int find_word(uint32_t id) {
    unsigned at = id & (INDEX_SIZE - 1);
    for (unsigned step = 0; step < INDEX_SIZE; ++step) {
        int i = word_index[at];
        if (i < 0) return -1;
        if (words[i].id == id) return i;
        at = (at + 1) & (INDEX_SIZE - 1);
    }
    return -1;
}
int index_for_word_id(uint32_t id) { return find_word(id); }
bool deck_is_complete(void) { return current_level && builtin_decks[deck_number()].complete; }
bool activate_deck(int level) {
    if (level != 4 && level != 6) return false;
    int d = level == 4 ? 0 : 1;
    const BuiltinDeck *deck = &builtin_decks[d];
    if (!deck->count || deck->count > MAX_WORDS || deck->bytes > MAX_DECK_BYTES) return false;
    if (current_level) {
        if (progress_dirty) save_progress();
        cached_save_ok[deck_number()] = save_ok;
    }
    current_level = level; progress = caches[d]; word_count = 0;
    memset(word_index, 0xff, sizeof(word_index));
    const char *p = deck->data, *end = p + deck->bytes;
    for (unsigned n = 0; n < deck->count; ++n) {
        const char *word = p, *zero = memchr(p, 0, (size_t)(end - p));
        if (!zero || zero == p || zero - p > 63) return false;
        p = zero + 1; zero = memchr(p, 0, (size_t)(end - p));
        if (!zero || zero == p || zero - p > 2047) return false;
        uint32_t id = word_id(word); unsigned at = id & (INDEX_SIZE - 1);
        while (word_index[at] >= 0) {
            if (words[word_index[at]].id == id) return false;
            at = (at + 1) & (INDEX_SIZE - 1);
        }
        words[word_count] = (Word){word, p, id}; word_index[at] = (int16_t)word_count++;
        p = zero + 1;
    }
    deck_label = level == 4 ? "四级词库" : "六级词库";
    if (!initialized[d]) {
        initialized[d] = true; progress_dirty = false; save_ok = storage_ok;
        load_progress(); cached_save_ok[d] = save_ok; dirty[d] = progress_dirty;
    }
    load_daily_progress();
    progress_dirty = dirty[d]||daily_progress_dirty(); save_ok = cached_save_ok[d] && storage_ok;
    return true;
}
static void put32(unsigned char *p, uint32_t n) {
    for (int i = 0; i < 4; ++i) p[i] = (n >> (8 * i)) & 255;
}
static uint32_t get32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t checksum(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u; while (n--) { h ^= *p++; h *= 16777619u; } return h;
}
static void save_path(char *out, size_t size, int slot, bool legacy) {
    if (legacy) snprintf(out, size, WORDDS_DATA_DIR "/progress%d.dat", slot);
    else snprintf(out, size, WORDDS_DATA_DIR "/cet%d-v4-%d.dat", current_level, slot);
}
bool probe_storage(void) {
    if (!storage_ok) return save_ok = false;
    mkdir(WORDDS_DATA_DIR, 0777);
    const char *path = WORDDS_DATA_DIR "/writecheck.tmp";
    FILE *f = fopen(path, "wb"); if (!f) return save_ok = false;
    bool ok = fputc('W', f) != EOF;
    if (fflush(f)) ok = false;
    if (fclose(f)) ok = false;
    if (remove(path)) ok = false;
    return save_ok = ok;
}
static unsigned char *read_save(const char *path, uint32_t *seq, unsigned *count, int *format, unsigned *options) {
    FILE *f=fopen(path,"rb");if (!f) return NULL;
    unsigned char head[24]={0};
    if (fread(head,1,20,f)!=20) { fclose(f);return NULL; }
    int version=!memcmp(head,"WDS2",4)?2:!memcmp(head,"WDS3",4)?3:!memcmp(head,"WDS4",4)?4:0;
    if (!version||(version==2&&current_level!=6)) { fclose(f);return NULL; }
    unsigned flags=0;
    if (version==4) {
        if (fread(head+20,1,4,f)!=4) { fclose(f);return NULL; }
        flags=get32(head+20);
        if ((flags&~0x701u)||((flags>>8)&7u)>MIX_SPACING) { fclose(f);return NULL; }
    }
    unsigned n=get32(head+8);uint32_t serial=get32(head+4);
    uint32_t guard=serial^n^(version==4?0x57445334u:0x57445332u);
    if (version!=2) guard^=(uint32_t)current_level<<24;
    if (version==4) guard^=flags;
    if (n>MAX_WORDS||get32(head+16)!=guard) { fclose(f);return NULL; }
    unsigned char *data=malloc((size_t)n*16+1);
    if (!data) { fclose(f);return NULL; }
    bool ok=fread(data,16,n,f)==n&&fgetc(f)==EOF&&checksum(data,(size_t)n*16)==get32(head+12);
    fclose(f);
    for (unsigned i=0;i<n&&ok;++i) {
        const unsigned char *record=data+i*16;
        if (version==4) {
            if (record[12]>1||record[13]>1||record[14]>1||get32(record+4)>MAX_WORDS+MIX_SPACING) ok=false;
        } else if (record[12]>7||(version==3&&record[13]>1)) ok=false;
    }
    if (!ok) { free(data);return NULL; }
    *seq=serial;*count=n;*format=version;*options=flags;return data;
}
void load_progress(void) {
    if (!storage_ok||!current_level) return;
    uint32_t seq[2]={0};unsigned count[2]={0},options[2]={0};int formats[2]={0};
    unsigned char *data[2]={NULL,NULL};char path[192];bool old_path=false;
    for (int i=0;i<2;++i) {
        save_path(path,sizeof(path),i,false);data[i]=read_save(path,&seq[i],&count[i],&formats[i],&options[i]);
    }
    if (!data[0]&&!data[1]) {
        for (int i=0;i<2;++i) {
            snprintf(path,sizeof(path),WORDDS_DATA_DIR "/cet%d-%d.dat",current_level,i);
            data[i]=read_save(path,&seq[i],&count[i],&formats[i],&options[i]);
        }
        old_path=data[0]||data[1];
    }
    if (!data[0]&&!data[1]&&current_level==6) {
        for (int i=0;i<2;++i) {
            save_path(path,sizeof(path),i,true);data[i]=read_save(path,&seq[i],&count[i],&formats[i],&options[i]);
        }
        old_path=data[0]||data[1];
    }
    int slot=data[0]?0:-1;
    if (data[1]&&(slot<0||(int32_t)(seq[1]-seq[0])>0)) slot=1;
    if (slot>=0) {
        int d=deck_number(),format=formats[slot];
        sequences[d]=seq[slot];active_slots[d]=old_path?-1:slot;
        memset(progress,0,sizeof(caches[d]));
        mixed_enabled[d]=format==4&&(options[slot]&1u);
        new_since_retry[d]=format==4?(options[slot]>>8)&7u:0;
        retry_cursor[d]=-1;
        for (unsigned k=0;k<count[slot];++k) {
            const unsigned char *p=data[slot]+k*16;int i=find_word(get32(p));
            if (i<0) continue;
            Progress *record=&progress[i];
            record->correct=(uint16_t)(p[8]|(p[9]<<8));record->wrong=(uint16_t)(p[10]|(p[11]<<8));
            record->studied=format==4?p[12]:(record->correct||record->wrong);
            record->marked=format==2?(record->wrong!=0):p[13];
            record->pending=format==4?p[14]:(record->wrong&&p[12]==0);
            record->retry_after=format==4?get32(p+4):0;
        }
        new_serial[d]=(unsigned)count_studied();
        if (format<4) {
            for (int i=0;i<word_count;++i) if (progress[i].pending) progress[i].retry_after=new_serial[d]+MIX_SPACING;
            progress_dirty=dirty[d]=true;
        }
    }
    free(data[0]);free(data[1]);
}
bool save_progress(void) {
    if (!current_level) return save_ok;
    int d=deck_number();
    if (!storage_ok) { cached_save_ok[d]=save_ok=false;return false; }
    mkdir(WORDDS_DATA_DIR,0777);size_t size=(size_t)word_count*16;
    unsigned char *data=calloc(size?size:1,1);if (!data) return save_ok=false;
    for (int i=0;i<word_count;++i) {
        unsigned char *p=data+i*16;const Progress *record=&progress[i];
        put32(p,words[i].id);put32(p+4,record->retry_after);
        p[8]=record->correct&255;p[9]=record->correct>>8;
        p[10]=record->wrong&255;p[11]=record->wrong>>8;
        p[12]=record->studied;p[13]=record->marked?1:0;p[14]=record->pending?1:0;
    }
    uint32_t next_sequence=sequences[d]+1;unsigned char head[24];memcpy(head,"WDS4",4);
    unsigned flags=(mixed_enabled[d]?1u:0u)|(new_since_retry[d]<<8);
    put32(head+4,next_sequence);put32(head+8,word_count);put32(head+12,checksum(data,size));
    put32(head+16,next_sequence^(uint32_t)word_count^0x57445334u^((uint32_t)current_level<<24)^flags);
    put32(head+20,flags);
    int slot=active_slots[d]==0?1:0;char path[192];save_path(path,sizeof(path),slot,false);
    FILE *f=fopen(path,"wb");bool ok=false;
    if (f) {
        ok=fwrite(head,1,24,f)==24&&fwrite(data,1,size,f)==size;
        if (fflush(f)) ok=false;
        if (fclose(f)) ok=false;
    }
    free(data);
    if (ok) { active_slots[d]=slot;sequences[d]=next_sequence;dirty[d]=false; }
    bool daily_ok=save_daily_progress();
    progress_dirty=dirty[d]||daily_progress_dirty();
    return cached_save_ok[d]=save_ok=ok&&daily_ok;
}
void mark_word(int i, bool marked) {
    if (i < 0 || i >= word_count) return;
    progress[i].marked = marked ? 1 : 0; progress_dirty = dirty[deck_number()] = true;
}
int count_marked(void) {
    int n = 0; for (int i = 0; i < word_count; ++i) if (progress[i].marked) ++n; return n;
}
int notebook_next(int current, int direction) {
    if (!word_count) return -1;
    if (current < 0) current = direction < 0 ? 0 : word_count - 1;
    for (int step = 1; step <= word_count; ++step) {
        int i = (current + direction * step) % word_count; if (i < 0) i += word_count;
        if (progress[i].marked) return i;
    }
    return -1;
}
int count_studied(void) {
    int count=0;for (int i=0;i<word_count;++i) if (progress[i].studied) ++count;return count;
}
int count_pending(void) {
    int count=0;for (int i=0;i<word_count;++i) if (progress[i].pending) ++count;return count;
}
bool mixed_review_enabled(void) { return current_level&&mixed_enabled[deck_number()]; }
void set_mixed_review(bool enabled) {
    if (!current_level) return;
    int d=deck_number();mixed_enabled[d]=enabled;new_since_retry[d]=0;
    progress_dirty=dirty[d]=true;
}
bool reset_current_deck(void) {
    if (!current_level) return false;
    int d=deck_number();
    for (int i=0;i<word_count;++i) {
        uint8_t marked=progress[i].marked;memset(&progress[i],0,sizeof(progress[i]));progress[i].marked=marked;
    }
    new_serial[d]=new_since_retry[d]=0;retry_cursor[d]=-1;progress_dirty=dirty[d]=true;
    /* Write both backup slots so a reset does not leave an older learned pass as fallback. */
    if (!save_progress()) return false;
    return save_progress();
}
void grade_word(int i,bool remembered) {
    if (i<0||i>=word_count) return;
    record_daily_word(i);
    int d=deck_number();Progress *record=&progress[i];
    if (!record->studied) {
        record->studied=1;++new_serial[d];
        if (mixed_enabled[d]&&new_since_retry[d]<MIX_SPACING) ++new_since_retry[d];
    } else if (record->pending) {
        new_since_retry[d]=0;retry_cursor[d]=i;
    }
    if (remembered) {
        if (record->correct<65535) ++record->correct;
        record->pending=0;record->retry_after=0;
    } else {
        if (record->wrong<65535) ++record->wrong;
        record->pending=1;record->retry_after=new_serial[d]+MIX_SPACING;record->marked=1;
    }
    progress_dirty=dirty[d]=true;
}
int select_next(int current,int mode) {
    if (mode==1) return notebook_next(current,1);
    int next=-1;
    for (int i=0;i<word_count;++i) if (!progress[i].studied) { next=i;break; }
    /* Interleaving happens only while learning new words, never as an endless review loop. */
    int d=deck_number();
    if (next>=0&&mixed_enabled[d]&&new_since_retry[d]>=MIX_SPACING) {
        for (int step=1;step<=word_count;++step) {
            int i=(retry_cursor[d]+step+word_count)%word_count;
            if (progress[i].studied&&progress[i].pending&&progress[i].retry_after<=new_serial[d]) return i;
        }
    }
    return next;
}
uint32_t next_utf8(const char **text) {
    const unsigned char *p = (const unsigned char *)*text; if (!*p) return 0;
    uint32_t code; int n;
    if (*p < 0x80) { *text += 1; return *p; }
    if (*p >= 0xC2 && *p <= 0xDF) { code = *p & 31; n = 2; }
    else if (*p >= 0xE0 && *p <= 0xEF) { code = *p & 15; n = 3; }
    else if (*p >= 0xF0 && *p <= 0xF4) { code = *p & 7; n = 4; }
    else { *text += 1; return '?'; }
    for (int i = 1; i < n; ++i) {
        if (!p[i] || (p[i] & 0xC0) != 0x80) { *text += 1; return '?'; }
        code = (code << 6) | (p[i] & 63);
    }
    *text += n;
    if ((n == 2 && code < 0x80) || (n == 3 && code < 0x800) || (n == 4 && code < 0x10000) ||
        (code >= 0xD800 && code <= 0xDFFF) || code > 0x10FFFF) return '?';
    return code;
}
const Glyph *lookup_glyph(uint32_t code) {
    unsigned lo = 0, hi = font_count;
    while (lo < hi) { unsigned mid = lo + (hi - lo) / 2; if (font_glyphs[mid].code < code) lo = mid + 1; else hi = mid; }
    if (lo < font_count && font_glyphs[lo].code == code) return &font_glyphs[lo];
    return code == '?' ? NULL : lookup_glyph('?');
}

static unsigned char ascii_lower(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : c;
}
static int compare_prefix(const char *word, const char *query) {
    while (*query) {
        unsigned char a=ascii_lower((unsigned char)*word), b=ascii_lower((unsigned char)*query);
        if (a!=b) return a<b?-1:1;
        ++word; ++query;
    }
    return 0;
}
const DictEntry *dictionary_get(int index) {
    return index>=0 && (unsigned)index<builtin_dictionary_count ? &builtin_dictionary[index] : NULL;
}
void dictionary_bounds(const char *query, int *first, int *count) {
    if (!query) query="";
    int lo=0,hi=(int)builtin_dictionary_count;
    while (lo<hi) {
        int mid=lo+(hi-lo)/2;
        if (compare_prefix(builtin_dictionary[mid].word,query)<0) lo=mid+1; else hi=mid;
    }
    *first=lo;hi=(int)builtin_dictionary_count;
    while (lo<hi) {
        int mid=lo+(hi-lo)/2;
        if (compare_prefix(builtin_dictionary[mid].word,query)<=0) lo=mid+1; else hi=mid;
    }
    *count=lo-*first;
}
const DictEntry *dictionary_exact(const char *word) {
    int first,count;dictionary_bounds(word,&first,&count);
    const DictEntry *entry=count?dictionary_get(first):NULL;
    return entry&&strlen(entry->word)==strlen(word)?entry:NULL;
}
