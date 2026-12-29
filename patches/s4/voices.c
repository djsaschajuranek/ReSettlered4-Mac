/* The game opens Miles with 28 voices for effects and drops every sound that finds none free. A busy
 * settlement lost a third of its hammer blows that way, and diggers fell silent. */
#include "addr.h"
#include "mod.h"

#define VOICES 96u

MOD_REPLACE(FN_SOUND_START)
{
    if (ARG(5) < VOICES)
        WD(ESP + 4 + 4 * 5, VOICES);
    MOD_ORIGINAL(FN_SOUND_START);
}

MOD("voices", 0);
