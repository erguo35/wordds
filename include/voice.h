#ifndef WORDDS_VOICE_H
#define WORDDS_VOICE_H
#include <stdbool.h>
void voice_init(void);
bool voice_play(const char *word);
const char *voice_status(void);
#endif
