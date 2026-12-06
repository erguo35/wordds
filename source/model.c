#include "model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef WORDDS_DATA_DIR
#define WORDDS_DATA_DIR "/wordds"
#endif
#define INDEX_SIZE 32768
Word words[MAX_WORDS];
static Progress caches[2][MAX_WORDS];
Progress *progress = caches[1];
static int16_t word_index[INDEX_SIZE];
static bool initialized[2], cached_save_ok[2], dirty[2];
static uint32_t sequences[2];
static int active_slots[2] = {-1, -1};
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
bool deck_is_complete(void) { return current_level && builtin_decks[deck_number()].complete; }
bool activate_deck(int level) {
    if (level != 4 && level != 6) return false;
    int d = level == 4 ? 0 : 1;
    const BuiltinDeck *deck = &builtin_decks[d];
    if (!deck->count || deck->count > MAX_WORDS || deck->bytes > MAX_DECK_BYTES) return false;
    if (current_level) {
        if (progress_dirty) save_progress();
        dirty[deck_number()] = progress_dirty; cached_save_ok[deck_number()] = save_ok;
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
    progress_dirty = dirty[d]; save_ok = cached_save_ok[d] && storage_ok;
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
    else snprintf(out, size, WORDDS_DATA_DIR "/cet%d-%d.dat", current_level, slot);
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
static unsigned char *read_save(const char *path, uint32_t *seq, unsigned *count, bool *legacy) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    unsigned char head[20];
    if (fread(head, 1, 20, f) != 20) { fclose(f); return NULL; }
    bool old = memcmp(head, "WDS2", 4) == 0;
    if ((!old && memcmp(head, "WDS3", 4)) || (old && current_level != 6)) { fclose(f); return NULL; }
    unsigned n = get32(head + 8); uint32_t s = get32(head + 4);
    uint32_t guard = s ^ n ^ 0x57445332u;
    if (!old) guard ^= (uint32_t)current_level << 24;
    if (n > MAX_WORDS || get32(head + 16) != guard) { fclose(f); return NULL; }
    unsigned char *data = malloc((size_t)n * 16 + 1);
    if (!data) { fclose(f); return NULL; }
    bool ok = fread(data, 16, n, f) == n && fgetc(f) == EOF && checksum(data, (size_t)n * 16) == get32(head + 12);
    fclose(f);
    for (unsigned i = 0; i < n && ok; ++i)
        if (data[i * 16 + 12] > 7 || (!old && data[i * 16 + 13] > 1)) ok = false;
    if (!ok) { free(data); return NULL; }
    *seq = s; *count = n; *legacy = old; return data;
}
void load_progress(void) {
    if (!storage_ok || !current_level) return;
    uint32_t seq[2] = {0}; unsigned count[2] = {0}; bool old[2] = {false};
    unsigned char *data[2] = {NULL, NULL}; char path[192]; bool migrated = false;
    for (int i = 0; i < 2; ++i) {
        save_path(path, sizeof(path), i, false); data[i] = read_save(path, &seq[i], &count[i], &old[i]);
    }
    if (!data[0] && !data[1] && current_level == 6) {
        for (int i = 0; i < 2; ++i) {
            save_path(path, sizeof(path), i, true); data[i] = read_save(path, &seq[i], &count[i], &old[i]);
        }
        migrated = data[0] || data[1];
    }
    int slot = data[0] ? 0 : -1;
    if (data[1] && (slot < 0 || (int32_t)(seq[1] - seq[0]) > 0)) slot = 1;
    if (slot >= 0) {
        int d = deck_number(); sequences[d] = seq[slot]; active_slots[d] = migrated ? -1 : slot;
        for (unsigned k = 0; k < count[slot]; ++k) {
            const unsigned char *p = data[slot] + k * 16; int i = find_word(get32(p));
            if (i < 0) continue;
            progress[i] = (Progress){get32(p + 4), (uint16_t)(p[8] | (p[9] << 8)),
                (uint16_t)(p[10] | (p[11] << 8)), p[12], old[slot] ? (p[10] || p[11]) : p[13]};
        }
        if (migrated) progress_dirty = dirty[d] = true;
    }
    free(data[0]); free(data[1]);
}
bool save_progress(void) {
    if (!current_level) return save_ok;
    int d = deck_number();
    if (!storage_ok) { cached_save_ok[d] = save_ok = false; return false; }
    mkdir(WORDDS_DATA_DIR, 0777); size_t size = (size_t)word_count * 16;
    unsigned char *data = calloc(size ? size : 1, 1); if (!data) return save_ok = false;
    for (int i = 0; i < word_count; ++i) {
        unsigned char *p = data + i * 16; Progress *s = &progress[i];
        put32(p, words[i].id); put32(p + 4, s->due);
        p[8] = s->correct & 255; p[9] = s->correct >> 8;
        p[10] = s->wrong & 255; p[11] = s->wrong >> 8; p[12] = s->level; p[13] = s->marked ? 1 : 0;
    }
    uint32_t next_sequence = sequences[d] + 1; unsigned char head[20]; memcpy(head, "WDS3", 4);
    put32(head + 4, next_sequence); put32(head + 8, word_count); put32(head + 12, checksum(data, size));
    put32(head + 16, next_sequence ^ (uint32_t)word_count ^ 0x57445332u ^ ((uint32_t)current_level << 24));
    int slot = active_slots[d] == 0 ? 1 : 0; char path[192]; save_path(path, sizeof(path), slot, false);
    FILE *f = fopen(path, "wb"); bool ok = false;
    if (f) {
        ok = fwrite(head, 1, 20, f) == 20 && fwrite(data, 1, size, f) == size;
        if (fflush(f)) ok = false;
        if (fclose(f)) ok = false;
    }
    free(data);
    if (ok) { active_slots[d] = slot; sequences[d] = next_sequence; dirty[d] = progress_dirty = false; }
    return cached_save_ok[d] = save_ok = ok;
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
void grade_word(int i, bool remembered, uint32_t now) {
    if (i < 0 || i >= word_count) return;
    static const unsigned days[] = {0, 1, 2, 4, 7, 15, 30, 60}; Progress *s = &progress[i];
    if (remembered) {
        if (s->correct < 65535) ++s->correct;
        if (s->level < 7) ++s->level;
        s->due = now + days[s->level] * 86400u;
    } else {
        if (s->wrong < 65535) ++s->wrong;
        s->level = 0; s->due = now + 60u; s->marked = 1;
    }
    progress_dirty = dirty[deck_number()] = true;
}
int select_next(int current, int mode, uint32_t now) {
    if (mode == 1) return notebook_next(current, 1);
    int best = -1; uint32_t best_due = UINT32_MAX;
    for (int step = 1; step <= word_count; ++step) {
        int i = (current + step + word_count) % word_count; Progress *s = &progress[i];
        if ((s->correct || s->wrong) && s->due <= now && s->due < best_due) { best = i; best_due = s->due; }
    }
    if (best >= 0) return best;
    for (int step = 1; step <= word_count; ++step) {
        int i = (current + step + word_count) % word_count;
        if (!progress[i].correct && !progress[i].wrong) return i;
    }
    return -1;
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
