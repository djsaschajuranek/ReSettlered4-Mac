/* The economy AI's building task is constructed with fields left unset. One is a countdown: it
 * starts with whatever the heap held, which differs between two computers, so their AI
 * players order at different ticks and a multiplayer game desyncs. All start at 0 instead. */
#include "addr.h"
#include "mod.h"

MOD_REPLACE(FN_ECO_BUILDING_TASK)
{
    uint32_t task = ECX;
    MOD_ORIGINAL(FN_ECO_BUILDING_TASK);
    WD(task + ECO_TASK_RESULT, 0);
    WD(task + ECO_TASK_STATE, 0);
    WD(task + ECO_TASK_RETRIES, 0);
    WD(task + ECO_TASK_COUNTDOWN, 0);
}

MOD("economy", 0);
