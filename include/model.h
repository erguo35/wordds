#ifndef WORDDS_MODEL_H
#define WORDDS_MODEL_H
#include <stdint.h>
#include <stdbool.h>
#define MAX_WORDS 12000
#define MAX_DECK_BYTES (1024 * 1024)
typedef struct { const char *word, *meaning; uint32_t id; } Word;
typedef struct { uint32_t retry_after; uint16_t correct, wrong; uint8_t studied, marked, pending; } Progress;
typedef struct { uint16_t code; uint8_t width; uint8_t bits[32]; } Glyph;
typedef struct { const char *data; unsigned bytes, count; int level; bool complete; } BuiltinDeck;
typedef struct { const char *word, *meaning, *phonetic; uint32_t audio_offset, audio_size; } DictEntry;
extern const Glyph font_glyphs[];
extern const unsigned font_count;
extern const BuiltinDeck builtin_decks[2];
extern const DictEntry builtin_dictionary[];
extern const unsigned builtin_dictionary_count;
extern const unsigned char voice_pack_signature[16];
extern const unsigned voice_pack_count;
extern Word words[MAX_WORDS];
extern Progress *progress;
extern int word_count, current_level;
extern bool storage_ok, save_ok, progress_dirty;
extern const char *deck_label;
uint32_t word_id(const char *text);
bool activate_deck(int level);
bool deck_is_complete(void);
void load_progress(void);
bool save_progress(void);
bool probe_storage(void);
void grade_word(int index, bool remembered);
void mark_word(int index, bool marked);
int count_marked(void);
int notebook_next(int current, int direction);
int select_next(int current, int mode);
int count_studied(void);
int count_pending(void);
bool mixed_review_enabled(void);
void set_mixed_review(bool enabled);
bool reset_current_deck(void);
int index_for_word_id(uint32_t id);
void set_calendar_day(uint32_t yyyymmdd);
uint32_t calendar_day_key(void);
unsigned count_practiced_today(void);
void record_daily_word(int index);
void load_daily_progress(void);
bool save_daily_progress(void);
bool daily_progress_dirty(void);
uint32_t next_utf8(const char **text);
const Glyph *lookup_glyph(uint32_t code);
const DictEntry *dictionary_get(int index);
void dictionary_bounds(const char *query, int *first, int *count);
const DictEntry *dictionary_exact(const char *word);
#endif
