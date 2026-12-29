/* The voice chat of two players (voice.c), heard and shown only while they are connected */
#ifndef S4R_VOICE_H
#define S4R_VOICE_H

#include <stdbool.h>

enum { VOICE_OPENING = 1, VOICE_SPEAKING = 2, VOICE_NO_SOUND = 4, VOICE_OTHER = 8 };

/* key: SDL's, by the layout; true when it is the one that speaks, which the game must not see */
bool voice_key(int key, bool down, bool typing);
int voice_state(void);

#endif
