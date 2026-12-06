#include "model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef WORDDS_DATA_DIR
#define WORDDS_DATA_DIR "/wordds"
#endif

Word words[MAX_WORDS];
Progress progress[MAX_WORDS];
int word_count;
bool storage_ok, save_ok;
const char *deck_label = "六级示例词库";
static char *deck_buffer;
static uint32_t sequence;
static int active_slot = -1;

uint32_t word_id(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

/* Entries point into one bounded buffer, avoiding thousands of allocations. */
static bool parse_deck(char *buffer) {
    int count = 0;
    char *line = buffer;
    while (*line && count < MAX_WORDS) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *cr = strchr(line, '\r');
        if (cr) *cr = 0;
        if (count == 0 && (unsigned char)line[0] == 0xEF &&
            (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) line += 3;
        char *tab = strchr(line, '\t');
        if (*line && *line != '#' && tab && tab != line && tab[1]) {
            *tab++ = 0;
            bool valid = strlen(line) <= 63 && strlen(tab) <= 2047;
            for (char *p = line; *p; ++p)
                if ((unsigned char)*p < 32 || (unsigned char)*p > 126) valid = false;
            uint32_t id = word_id(line);
            /* Skip duplicates and hash collisions: progress has a unique stable key. */
            for (int j = 0; j < count && valid; ++j)
                if (words[j].id == id) valid = false;
            if (valid) words[count++] = (Word){line, tab, id};
        }
        if (!next) break;
        line = next;
    }
    word_count = count;
    return count > 0;
}

bool load_deck(void) {
    FILE *f = storage_ok ? fopen(WORDDS_DATA_DIR "/words.tsv", "rb") : NULL;
    if (f) {
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        rewind(f);
        if (size > 0 && size <= MAX_DECK_BYTES) {
            deck_buffer = malloc((size_t)size + 1);
            if (deck_buffer) {
                size_t n = fread(deck_buffer, 1, (size_t)size, f);
                deck_buffer[n] = 0;
                bool ok = n == (size_t)size && parse_deck(deck_buffer);
                fclose(f);
                if (ok) { deck_label = "外置词库"; return true; }
                free(deck_buffer); deck_buffer = NULL;
                f = NULL;
            }
        }
        if (f) fclose(f);
    }
    deck_buffer = malloc(strlen(demo_deck) + 1);
    if (!deck_buffer) return false;
    strcpy(deck_buffer, demo_deck);
    return parse_deck(deck_buffer);
}

/* Fixed little-endian records; never write compiler-dependent struct layouts.
   Two rotating slots retain the previous valid save after interruption. */
static void put32(unsigned char *p, uint32_t n) {
    for (int i = 0; i < 4; ++i) p[i] = (n >> (8 * i)) & 255;
}
static uint32_t get32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t checksum(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}
static unsigned char *read_save(const char *path, uint32_t *seq, unsigned *count) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    unsigned char head[20];
    if (fread(head, 1, 20, f) != 20 || memcmp(head, "WDS2", 4)) { fclose(f); return NULL; }
    unsigned n = get32(head + 8);
    uint32_t s = get32(head + 4);
    if (n > MAX_WORDS || get32(head + 16) != (s ^ n ^ 0x57445332u)) { fclose(f); return NULL; }
    unsigned char *data = malloc((size_t)n * 16 + 1);
    if (!data) { fclose(f); return NULL; }
    bool ok = fread(data, 16, n, f) == n && fgetc(f) == EOF &&
              checksum(data, (size_t)n * 16) == get32(head + 12);
    fclose(f);
    for (unsigned i = 0; i < n && ok; ++i) if (data[i * 16 + 12] > 7) ok = false;
    if (!ok) { free(data); return NULL; }
    *seq = s; *count = n;
    return data;
}
void load_progress(void) {
    if (!storage_ok) return;
    uint32_t seq[2] = {0}; unsigned count[2] = {0};
    unsigned char *data[2] = {
        read_save(WORDDS_DATA_DIR "/progress0.dat", &seq[0], &count[0]),
        read_save(WORDDS_DATA_DIR "/progress1.dat", &seq[1], &count[1])
    };
    int slot = data[0] ? 0 : -1;
    if (data[1] && (slot < 0 || (int32_t)(seq[1] - seq[0]) > 0)) slot = 1;
    if (slot >= 0) {
        sequence = seq[slot]; active_slot = slot;
        for (unsigned k = 0; k < count[slot]; ++k) {
            const unsigned char *p = data[slot] + k * 16;
            uint32_t id = get32(p);
            for (int i = 0; i < word_count; ++i) if (words[i].id == id) {
                progress[i] = (Progress){get32(p + 4),
                    (uint16_t)(p[8] | (p[9] << 8)), (uint16_t)(p[10] | (p[11] << 8)), p[12]};
                break;
            }
        }
    }
    free(data[0]); free(data[1]);
}
bool save_progress(void) {
    if (!storage_ok) return save_ok = false;
    mkdir(WORDDS_DATA_DIR, 0777);
    size_t size = (size_t)word_count * 16;
    unsigned char *data = calloc(size ? size : 1, 1);
    if (!data) return save_ok = false;
    for (int i = 0; i < word_count; ++i) {
        unsigned char *p = data + i * 16; Progress *s = &progress[i];
        put32(p, words[i].id); put32(p + 4, s->due);
        p[8] = s->correct & 255; p[9] = s->correct >> 8;
        p[10] = s->wrong & 255; p[11] = s->wrong >> 8;
        p[12] = s->level;
    }
    uint32_t next_sequence = sequence + 1;
    unsigned char head[20]; memcpy(head, "WDS2", 4);
    put32(head + 4, next_sequence); put32(head + 8, word_count);
    put32(head + 12, checksum(data, size));
    put32(head + 16, next_sequence ^ (uint32_t)word_count ^ 0x57445332u);
    int slot = active_slot == 0 ? 1 : 0;
    FILE *f = fopen(slot ? WORDDS_DATA_DIR "/progress1.dat" : WORDDS_DATA_DIR "/progress0.dat", "wb");
    bool ok = false;
    if (f) {
        ok = fwrite(head, 1, 20, f) == 20 && fwrite(data, 1, size, f) == size;
        if (fflush(f)) ok = false;
        if (fclose(f)) ok = false;
    }
    free(data);
    if (ok) { active_slot = slot; sequence = next_sequence; }
    return save_ok = ok;
}

void grade_word(int i, bool remembered, uint32_t now) {
    static const unsigned days[] = {0, 1, 2, 4, 7, 15, 30, 60};
    Progress *s = &progress[i];
    if (remembered) {
        if (s->correct < 65535) ++s->correct;
        if (s->level < 7) ++s->level;
        s->due = now + days[s->level] * 86400u;
    } else {
        if (s->wrong < 65535) ++s->wrong;
        s->level = 0; s->due = now + 60u;
    }
}
/* Mode 0: overdue first, then unseen. Mode 1: unresolved mistakes only. */
int select_next(int current, int mode, uint32_t now) {
    int best = -1; uint32_t best_due = UINT32_MAX;
    for (int step = 1; step <= word_count; ++step) {
        int i = (current + step + word_count) % word_count;
        Progress *s = &progress[i];
        if (mode == 1) {
            if (s->wrong && s->level == 0 && i != current) return i;
        } else if ((s->correct || s->wrong) && s->due <= now && s->due < best_due) {
            best = i; best_due = s->due;
        }
    }
    if (mode == 1) {
        if (current >= 0 && progress[current].wrong && progress[current].level == 0) return current;
        return -1;
    }
    if (best >= 0) return best;
    for (int step = 1; step <= word_count; ++step) {
        int i = (current + step + word_count) % word_count;
        if (!progress[i].correct && !progress[i].wrong) return i;
    }
    return -1;
}

uint32_t next_utf8(const char **text) {
    const unsigned char *p = (const unsigned char *)*text;
    if (!*p) return 0;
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
    if ((n == 2 && code < 0x80) || (n == 3 && code < 0x800) ||
        (n == 4 && code < 0x10000) || (code >= 0xD800 && code <= 0xDFFF) || code > 0x10FFFF) return '?';
    return code;
}
const Glyph *lookup_glyph(uint32_t code) {
    unsigned lo = 0, hi = font_count;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (font_glyphs[mid].code < code) lo = mid + 1; else hi = mid;
    }
    if (lo < font_count && font_glyphs[lo].code == code) return &font_glyphs[lo];
    return code == '?' ? NULL : lookup_glyph('?');
}
