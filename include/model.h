#ifndef WORDDS_MODEL_H
#define WORDDS_MODEL_H
#include <stdint.h>
#include <stdbool.h>
#define MAX_WORDS 8000
#define MAX_DECK_BYTES (1024 * 1024)
typedef struct { char *word; char *meaning; uint32_t id; } Word;
typedef struct { uint32_t due; uint16_t correct, wrong; uint8_t level; } Progress;
typedef struct { uint16_t code; uint8_t width; uint8_t bits[32]; } Glyph;
extern const Glyph font_glyphs[];
extern const unsigned font_count;
extern const char demo_deck[];
extern Word words[MAX_WORDS];
extern Progress progress[MAX_WORDS];
extern int word_count;
extern bool storage_ok, save_ok;
extern const char *deck_label;
uint32_t word_id(const char *text);
bool load_deck(void);
void load_progress(void);
bool save_progress(void);
void grade_word(int index, bool remembered, uint32_t now);
int select_next(int current, int mode, uint32_t now);
uint32_t next_utf8(const char **text);
const Glyph *lookup_glyph(uint32_t code);
#endif
